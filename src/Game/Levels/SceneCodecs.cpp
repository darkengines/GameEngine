#include "SceneCodecs.hpp"

#include <stdexcept>

#include "../../Assets/AssetManager.hpp"
#include "../../Assets/Components/ModelInstance.hpp"
#include "../../Editors/Components/Decal.hpp"
#include "../../Editors/Components/InstanceOwnedMaterial.hpp"
#include "../../Editors/DecalFactory.hpp"
#include "../../Editors/MaterialTools.hpp"
#include "../../Graphics/SynchronizationState.hpp"
#include "../../Lights/Components/Light.hpp"
#include "../../Lights/Models/Light.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/PrefabInstance.hpp"
#include "../Components/PrefabKeys.hpp"
#include "SceneLoadContext.hpp"

namespace drk::Game::Levels::SceneCodecs {
	namespace {
		using drk::Spatials::Components::Relative;
		using drk::Spatials::Components::Spatial;

		glm::vec3 readVec3(const nlohmann::json &array) {
			return { array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		// Stored as [x, y, z, w] (matches glm's own accessor order), unlike
		// glm::quat's constructor which takes w first.
		glm::quat readQuatXYZW(const nlohmann::json &array) {
			return { array[3].get<float>(), array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		nlohmann::json vec3Json(const glm::vec3 &v) { return { v.x, v.y, v.z }; }
		nlohmann::json quatJson(const glm::quat &q) { return { q.x, q.y, q.z, q.w }; }

		SceneLoadContext &sceneContextOf(Assets::ComponentLoadContext &context) {
			auto *sceneContext = static_cast<SceneLoadContext *>(context.sceneContext);
			if (!sceneContext)
				throw std::runtime_error("SceneCodecs: load context has no sceneContext - only usable via SceneSerializer");
			return *sceneContext;
		}

		void registerPrefabPlacement(Assets::ComponentRegistry &registry) {
			registry.registerCodec("PrefabPlacement",
				{
					.load =
						[](entt::entity, const nlohmann::json &json, Assets::ComponentLoadContext &context) {
							auto &sceneContext = sceneContextOf(context);
							auto &prefabFactory = sceneContext.prefabFactory;
							auto &loaded = sceneContext.result;
							const bool gameMode = sceneContext.gameMode;
							auto &registry = context.registry;

							sceneContext.lastCreatedRoot = entt::null;
							Prefabs::PrefabDef definition{
								.type = json.value("prefabType", std::string()),
								.position = readVec3(json["position"]),
								.rotation = readQuatXYZW(json["rotationXYZW"]),
								.size = readVec3(json["size"]),
							};
							if (definition.type.empty() || !prefabFactory.getRegistry().find(definition.type))
								return;

							// Replicates LevelSerializer::load's exact
							// identity-based branching, so a scene behaves
							// identically to an equivalent levels/*.json for
							// prefab content.
							if (definition.type == PrefabKeys::PlayerSpawn) {
								loaded.playerSpawn = definition.position;
								if (gameMode)
									return;
							} else if (definition.type == PrefabKeys::EnemySpawner) {
								loaded.enemySpawnPoints.push_back(definition.position);
								if (gameMode)
									return;
							} else if (definition.type == PrefabKeys::PointLight) {
								glm::vec4 color{ 256.0f, 256.0f, 256.0f, 1.0f };
								if (json.contains("color"))
									color = { json["color"][0], json["color"][1], json["color"][2], 1.0f };
								if (gameMode) {
									loaded.pointLights.push_back({ definition.position, color });
									return;
								}
								const auto lightEntity = prefabFactory.instantiate(definition);
								auto &light = registry.get<Lights::Components::Light>(lightEntity);
								light.ambientColor = light.diffuseColor = light.specularColor = color;
								registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Light>>(
									lightEntity, 4u);
								Spatials::Systems::SpatialSystem::makeDirty(registry, lightEntity);
								sceneContext.lastCreatedRoot = lightEntity;
								return;
							}

							const auto entity = prefabFactory.instantiate(definition);
							sceneContext.lastCreatedRoot = entity;
							if (definition.type == PrefabKeys::Pillar) {
								loaded.obstacleDiscs.push_back({ definition.position.x,
									definition.position.z,
									0.0f,
									glm::length(glm::vec2(definition.size.x, definition.size.z)) * 0.5f + 0.2f });
							} else if (definition.type == PrefabKeys::HealthPickup) {
								loaded.healthPickups.push_back(entity);
							}
						},
					.save =
						[](entt::entity source, nlohmann::json &json, Assets::ComponentSaveContext &context) {
							const auto *instance = context.registry.try_get<Components::PrefabInstance>(source);
							if (!instance)
								return false;
							const auto &spatial = context.registry.get<Spatial<Relative>>(source);

							// Same primitive-vs-composite size-reconstruction
							// asymmetry as LevelSerializer::save: primitives
							// bake size into scale at creation, composites
							// keep scale at 1 so any deviation is gizmo-
							// scaling on top of the authored size.
							const bool isPrimitive = instance->type == PrefabKeys::Floor ||
								instance->type == PrefabKeys::Wall || instance->type == PrefabKeys::Pillar;
							const glm::vec3 size =
								isPrimitive ? glm::vec3(spatial.scale) : instance->size * glm::vec3(spatial.scale);

							json["prefabType"] = instance->type;
							json["position"] = vec3Json(glm::vec3(spatial.position));
							json["rotationXYZW"] = quatJson(spatial.rotation);
							json["size"] = vec3Json(size);
							if (instance->type == PrefabKeys::PointLight) {
								if (const auto *light = context.registry.try_get<Lights::Components::Light>(source))
									json["color"] = vec3Json(glm::vec3(light->diffuseColor));
							}
							return true;
						},
				});
		}

		void registerModelReference(Assets::ComponentRegistry &registry) {
			registry.registerCodec("ModelReference",
				{
					.load =
						[](entt::entity, const nlohmann::json &json, Assets::ComponentLoadContext &context) {
							auto &sceneContext = sceneContextOf(context);
							const auto assetDirectory = json.value("assetDirectory", std::string());
							const auto position = readVec3(json["position"]);
							const auto rotation = readQuatXYZW(json["rotationXYZW"]);
							const auto scale = readVec3(json["scale"]);
							const bool includeAnimations = json.value("includeAnimations", true);

							const auto rootEntity = sceneContext.assetManager.instantiate(
								assetDirectory, position, rotation, scale, includeAnimations);
							context.registry.emplace<Assets::Components::ModelInstance>(
								rootEntity, Assets::Components::ModelInstance{ assetDirectory, includeAnimations });
							sceneContext.lastCreatedRoot = rootEntity;
						},
					.save =
						[](entt::entity source, nlohmann::json &json, Assets::ComponentSaveContext &context) {
							const auto *modelInstance = context.registry.try_get<Assets::Components::ModelInstance>(source);
							if (!modelInstance)
								return false;
							const auto &spatial = context.registry.get<Spatial<Relative>>(source);
							json["assetDirectory"] = modelInstance->assetDirectory;
							json["position"] = vec3Json(glm::vec3(spatial.position));
							json["rotationXYZW"] = quatJson(spatial.rotation);
							json["scale"] = vec3Json(glm::vec3(spatial.scale));
							json["includeAnimations"] = modelInstance->includeAnimations;
							return true;
						},
				});
		}
		int idFromEntity(Assets::ComponentSaveContext &context, entt::entity entity) {
			const auto found = context.idByEntity.find(entity);
			return found == context.idByEntity.end() ? -1 : found->second;
		}

		entt::entity entityFromId(Assets::ComponentLoadContext &context, int id) {
			const auto found = context.idToEntity.find(id);
			return found == context.idToEntity.end() ? entt::null : found->second;
		}

		// Decals: rebuilt from texture path + transform via DecalFactory,
		// same create-own-root-and-orphan-the-placeholder shape as
		// PrefabPlacement/ModelReference.
		void registerDecal(Assets::ComponentRegistry &registry) {
			registry.registerCodec("Decal",
				{
					.load =
						[](entt::entity, const nlohmann::json &json, Assets::ComponentLoadContext &context) {
							auto &sceneContext = sceneContextOf(context);
							sceneContext.lastCreatedRoot = entt::null;
							if (!sceneContext.decalFactory)
								return;
							const auto rootEntity = sceneContext.decalFactory->placeWithTransform(
								json.value("texturePath", std::string()),
								readVec3(json["position"]),
								readQuatXYZW(json["rotationXYZW"]),
								{ json.value("sizeX", 0.5f), json.value("sizeY", 0.5f) });
							sceneContext.lastCreatedRoot = rootEntity;
						},
					.save =
						[](entt::entity source, nlohmann::json &json, Assets::ComponentSaveContext &context) {
							const auto *decal = context.registry.try_get<drk::Editors::Components::Decal>(source);
							if (!decal)
								return false;
							const auto &spatial = context.registry.get<Spatial<Relative>>(source);
							json["texturePath"] = decal->texturePath;
							json["sizeX"] = decal->size.x;
							json["sizeY"] = decal->size.y;
							json["position"] = vec3Json(glm::vec3(spatial.position));
							json["rotationXYZW"] = quatJson(spatial.rotation);
							return true;
						},
				});
		}

		// Per-object material overrides: references "Material" entities saved
		// alongside the placements in the same manifest (through the
		// BuiltinCodecs fallback - see SceneSerializer). Parts are indexed in
		// MaterialTools::collectMeshParts' stable depth-first order. MUST be
		// registered after PrefabPlacement/ModelReference: its load() applies
		// to the root the placement codec of the same manifest entity just
		// created (SceneLoadContext::lastCreatedRoot).
		void registerMaterialOverride(Assets::ComponentRegistry &registry) {
			registry.registerCodec("MaterialOverride",
				{
					.load =
						[](entt::entity, const nlohmann::json &json, Assets::ComponentLoadContext &context) {
							auto &sceneContext = sceneContextOf(context);
							const auto rootEntity = sceneContext.lastCreatedRoot;
							if (rootEntity == entt::null || !context.registry.valid(rootEntity))
								return;
							const auto parts = drk::Editors::MaterialTools::collectMeshParts(context.registry, rootEntity);
							for (const auto &overrideJson : json.value("overrides", nlohmann::json::array())) {
								const auto partIndex = overrideJson.value("part", -1);
								const auto materialEntity = entityFromId(context, overrideJson.value("material", -1));
								if (partIndex < 0 || partIndex >= static_cast<int>(parts.size()) ||
									materialEntity == entt::null)
									continue;
								context.registry.emplace_or_replace<Materials::Components::MaterialReference>(
									parts[partIndex], materialEntity);
								// Scene-owned material: destroyed together with
								// the (first) part referencing it on scene
								// clear, like any unsaved material.
								context.registry.emplace_or_replace<drk::Editors::Components::InstanceOwnedMaterial>(
									materialEntity);
							}
							// Draws are emitted after load (the instances are
							// brand new), so emitDraws/updateDraw pick the
							// override up naturally - no resync needed here.
						},
					.save =
						[](entt::entity source, nlohmann::json &json, Assets::ComponentSaveContext &context) {
							// Const-cast: collectMeshParts only reads, but entt
							// views are non-const registry API.
							auto &mutableRegistry = const_cast<entt::registry &>(context.registry);
							const auto parts = drk::Editors::MaterialTools::collectMeshParts(mutableRegistry, source);
							nlohmann::json overridesJson = nlohmann::json::array();
							for (int partIndex = 0; partIndex < static_cast<int>(parts.size()); partIndex++) {
								const auto *overrideReference =
									context.registry.try_get<Materials::Components::MaterialReference>(parts[partIndex]);
								if (!overrideReference)
									continue;
								const auto materialId = idFromEntity(context, overrideReference->materialEntity);
								if (materialId < 0)
									continue;
								nlohmann::json overrideJson;
								overrideJson["part"] = partIndex;
								overrideJson["material"] = materialId;
								overridesJson.push_back(std::move(overrideJson));
							}
							if (overridesJson.empty())
								return false;
							json["overrides"] = std::move(overridesJson);
							return true;
						},
				});
		}
	}  // namespace

	const Assets::ComponentRegistry &registry() {
		static const Assets::ComponentRegistry instance = [] {
			Assets::ComponentRegistry registry;
			registerPrefabPlacement(registry);
			registerModelReference(registry);
			registerDecal(registry);
			registerMaterialOverride(registry);
			return registry;
		}();
		return instance;
	}
}  // namespace drk::Game::Levels::SceneCodecs
