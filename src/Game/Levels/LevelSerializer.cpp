#include "LevelSerializer.hpp"

#include <fstream>
#include <nlohmann/json.hpp>

#include "../../BoundingVolumes/Components/Draw.hpp"
#include "../../Editors/DecalFactory.hpp"
#include "../../Editors/MaterialLibrary.hpp"
#include "../../Editors/MaterialTools.hpp"
#include "../../Graphics/SynchronizationState.hpp"
#include "../../Lights/Components/Light.hpp"
#include "../../Lights/Models/Light.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Nodes/Components/NodeMeshCollection.hpp"
#include "../../Scenes/Draws/SceneDraw.hpp"
#include "../../Scenes/Draws/ShadowSceneDraw.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/ParkedLight.hpp"
#include "../Components/PrefabInstance.hpp"
#include "../Components/PrefabKeys.hpp"

namespace drk::Game::Levels {
	namespace {
		// Destroys a prefab root, its scene-graph children and their mesh
		// instance entities. Shared cached meshes/materials are left alone.
		void destroyPrefabTree(entt::registry &registry, entt::entity entity) {
			if (auto *node = registry.try_get<Nodes::Components::Node>(entity)) {
				for (auto child : node->children)
					destroyPrefabTree(registry, child);
			}
			if (auto *collection = registry.try_get<Nodes::Components::NodeMeshCollection>(entity)) {
				for (auto nodeMeshEntity : collection->nodeMeshes)
					registry.destroy(nodeMeshEntity);
			}
			registry.destroy(entity);
		}

		// Draw entities reference their sources by entity id and are only
		// revisited while their SynchronizationState lasts; destroying prefabs
		// would leave stale draws still rendering freed geometry. Sweep them.
		//
		// Real bug found while adding level-load test coverage this session:
		// AxisAlignedBoundingBoxSystem::emitDraws() builds its debug-outline
		// SceneDraw with a designated initializer that never sets
		// `.nodeEntity` (declared first, not listed) - C++20 designated-init
		// aggregate rules zero-initialize any field not listed, so it becomes
		// entt::entity{0}, NOT entt::null. If entity 0 happens to be some
		// other, still-alive entity (routine in a live registry - entt hands
		// out low ids first), `registry.valid(draw.nodeEntity)` reads TRUE
		// forever, so the sweep above never condemns it - even after the
		// NodeMesh it actually describes (BoundingVolumes::Components::
		// Draw::boundingVolumeEntity, a distinct field this draw type
		// actually uses) is long gone. The dangling draw survives every
		// clear(), and the next AxisAlignedBoundingBoxSystem::updateDraw()
		// dereferences the destroyed entity's freed Stores::StoreItem -
		// reproduced as a 100%-repeatable access violation (MSVC debug-heap
		// poison pattern 0xbaadf00d) by scripting a clear()-then-load() level
		// swap, the exact sequence PrefabPalette's own "Load level..." button
		// already performs. Checking `Components::Draw::boundingVolumeEntity`
		// here (in addition to the existing nodeEntity-based checks, which
		// stay correct for the draw types that actually populate that field)
		// closes the real gap without touching AxisAlignedBoundingBoxSystem
		// itself.
		void destroyStaleDraws(entt::registry &registry) {
			std::vector<entt::entity> stale;
			registry.view<Scenes::Draws::SceneDraw>().each(
				[&](entt::entity entity, const Scenes::Draws::SceneDraw &draw) {
					if (!registry.valid(draw.nodeEntity))
						stale.push_back(entity);
				});
			registry.view<Scenes::Draws::ShadowSceneDraw>().each(
				[&](entt::entity entity, const Scenes::Draws::ShadowSceneDraw &draw) {
					if (!registry.valid(draw.nodeEntity) || !registry.valid(draw.lightEntity) ||
						!registry.valid(draw.lightPerspectiveEntity))
						stale.push_back(entity);
				});
			registry.view<BoundingVolumes::Components::Draw>().each(
				[&](entt::entity entity, const BoundingVolumes::Components::Draw &draw) {
					if (!registry.valid(draw.boundingVolumeEntity))
						stale.push_back(entity);
				});
			for (auto entity : stale)
				registry.destroy(entity);
		}

		// Pooled lights are parked instead of destroyed: their GPU store slots
		// are iterated linearly by the shaders and never freed, so a destroyed
		// light would keep lighting the scene with stale data.
		void parkLightPrefab(entt::registry &registry, entt::entity entity) {
			registry.remove<Components::PrefabInstance>(entity);
			registry.emplace_or_replace<Components::ParkedLight>(entity);
			auto &relative = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
			relative.position = glm::vec4(0.0f, -500.0f, 0.0f, 1.0f);
			auto &light = registry.get<Lights::Components::Light>(entity);
			light.ambientColor = light.diffuseColor = light.specularColor = glm::vec4(0.0f);
			registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Light>>(entity, 4u);
			Spatials::Systems::SpatialSystem::makeDirty(registry, entity);
		}
	}  // namespace

	bool LevelSerializer::save(entt::registry &registry, const std::string &path) {
		nlohmann::json levelJson;
		levelJson["version"] = 1;
		auto &entries = levelJson["entities"] = nlohmann::json::array();

		auto view = registry.view<Components::PrefabInstance,
			Spatials::Components::Spatial<Spatials::Components::Relative>>();
		view.each([&](entt::entity entity,
					  const Components::PrefabInstance &instance,
					  const Spatials::Components::Spatial<Spatials::Components::Relative> &spatial) {
			// The authored size absorbs any gizmo scaling applied afterwards:
			// primitives carry their size in the spatial scale, composites keep
			// scale (1,1,1) at creation so any deviation is user scaling.
			glm::vec3 size = instance.size;
			const glm::vec3 scale(spatial.scale);
			const bool isPrimitive = instance.type == PrefabKeys::Floor || instance.type == PrefabKeys::Wall ||
				instance.type == PrefabKeys::Pillar;
			if (isPrimitive)
				size = scale;
			else
				size = instance.size * scale;

			nlohmann::json entry{
				{ "type", instance.type },
				{ "position", { spatial.position.x, spatial.position.y, spatial.position.z } },
				{ "rotation", { spatial.rotation.x, spatial.rotation.y, spatial.rotation.z, spatial.rotation.w } },
				{ "size", { size.x, size.y, size.z } },
			};
			if (instance.type == PrefabKeys::PointLight) {
				if (const auto *light = registry.try_get<Lights::Components::Light>(entity))
					entry["color"] = { light->diffuseColor.r, light->diffuseColor.g, light->diffuseColor.b };
			}
			entries.push_back(std::move(entry));
		});

		std::ofstream file(path);
		if (!file.is_open())
			return false;
		file << levelJson.dump(1, '\t');
		return true;
	}

	LoadedLevel LevelSerializer::load(entt::registry &registry,
		Prefabs::PrefabFactory &factory,
		const std::string &path,
		bool gameMode,
		drk::Editors::MaterialLibrary *materialLibrary,
		drk::Editors::DecalFactory *decalFactory) {
		LoadedLevel loaded;
		std::ifstream file(path);
		if (!file.is_open())
			return loaded;
		nlohmann::json levelJson;
		file >> levelJson;

		for (const auto &entry : levelJson.value("entities", nlohmann::json::array())) {
			const auto type = entry.value("type", "");
			if (type.empty() || !factory.getRegistry().find(type))
				continue;
			const auto &positionJson = entry["position"];
			const auto &rotationJson = entry["rotation"];
			const auto &sizeJson = entry["size"];
			Prefabs::PrefabDef definition{
				.type = type,
				.position = { positionJson[0], positionJson[1], positionJson[2] },
				.rotation = glm::quat(rotationJson[3], rotationJson[0], rotationJson[1], rotationJson[2]),
				.size = { sizeJson[0], sizeJson[1], sizeJson[2] },
			};

			if (type == PrefabKeys::PlayerSpawn) {
				loaded.playerSpawn = definition.position;
				if (gameMode)
					continue;
			} else if (type == PrefabKeys::EnemySpawner) {
				loaded.enemySpawnPoints.push_back(definition.position);
				if (gameMode)
					continue;
			} else if (type == PrefabKeys::PointLight) {
				glm::vec4 color{ 256.0f, 256.0f, 256.0f, 1.0f };
				if (entry.contains("color"))
					color = { entry["color"][0], entry["color"][1], entry["color"][2], 1.0f };
				if (gameMode) {
					loaded.pointLights.push_back({ definition.position, color });
					continue;
				}
				// Editor: real light (factory recycles a parked one when
				// available), then the authored color is applied.
				const auto lightEntity = factory.instantiate(definition);
				auto &light = registry.get<Lights::Components::Light>(lightEntity);
				light.ambientColor = light.diffuseColor = light.specularColor = color;
				registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Light>>(lightEntity, 4u);
				Spatials::Systems::SpatialSystem::makeDirty(registry, lightEntity);
				continue;
			}

			const auto entity = factory.instantiate(definition);

			if (type == PrefabKeys::Pillar) {
				loaded.obstacleDiscs.push_back({ definition.position.x,
					definition.position.z,
					0.0f,
					glm::length(glm::vec2(definition.size.x, definition.size.z)) * 0.5f + 0.2f });
			} else if (type == PrefabKeys::HealthPickup) {
				loaded.healthPickups.push_back(entity);
			}

			if (materialLibrary && entry.contains("materialDirectory")) {
				// All mesh parts, not just the first: for a multi-part
				// composite (Stairs/Arch/Corridor) this paints every step/
				// wall/lintel with the same material - not per-part-precise
				// (a Corridor's ceiling stays the same material as its
				// walls), but far better than leaving the default vertex
				// color, and exactly right for the single-part prefabs
				// (Floor/Wall/Pillar/Box/Plane/Sphere) most levels build with.
				const auto parts = drk::Editors::MaterialTools::collectMeshParts(registry, entity);
				if (!parts.empty()) {
					const auto materialEntity = materialLibrary->loadMaterial(entry["materialDirectory"].get<std::string>());
					if (materialEntity != entt::null)
						for (const auto part : parts)
							registry.emplace_or_replace<Materials::Components::MaterialReference>(part, materialEntity);
				}
			}
		}

		if (decalFactory) {
			for (const auto &decalJson : levelJson.value("decals", nlohmann::json::array())) {
				const auto &positionJson = decalJson["position"];
				const auto &rotationJson = decalJson["rotationXYZW"];
				decalFactory->placeWithTransform(decalJson.value("texturePath", std::string()),
					{ positionJson[0], positionJson[1], positionJson[2] },
					glm::quat(rotationJson[3], rotationJson[0], rotationJson[1], rotationJson[2]),
					{ decalJson.value("sizeX", 0.5f), decalJson.value("sizeY", 0.5f) });
			}
		}
		return loaded;
	}

	void LevelSerializer::clear(entt::registry &registry) {
		std::vector<entt::entity> roots;
		std::vector<entt::entity> lights;
		registry.view<Components::PrefabInstance>().each(
			[&](entt::entity entity, const Components::PrefabInstance &instance) {
				if (instance.type == PrefabKeys::PointLight)
					lights.push_back(entity);
				else
					roots.push_back(entity);
			});
		for (auto entity : lights)
			parkLightPrefab(registry, entity);
		for (auto entity : roots)
			destroyPrefabTree(registry, entity);
		destroyStaleDraws(registry);
	}
}  // namespace drk::Game::Levels
