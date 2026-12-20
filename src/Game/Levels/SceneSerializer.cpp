#include "SceneSerializer.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>

#include "../../BoundingVolumes/Components/Draw.hpp"

#include "../../Assets/AssetManager.hpp"
#include "../../Assets/Components/ModelInstance.hpp"
#include "../../Editors/Components/Decal.hpp"
#include "../../Editors/DecalFactory.hpp"
#include "../../Editors/MaterialTools.hpp"
#include "../../Materials/Components/Material.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Scenes/Draws/SceneDraw.hpp"
#include "../../Scenes/Draws/ShadowSceneDraw.hpp"
#include "../Components/PrefabInstance.hpp"
#include "SceneCodecs.hpp"
#include "SceneLoadContext.hpp"
#include "SceneManifestFormat.hpp"

namespace drk::Game::Levels {
	bool SceneSerializer::save(entt::registry &registry, const std::filesystem::path &sceneDirectory) {
		// Candidate set: every PrefabInstance-tagged root (placed prefabs) or
		// ModelInstance-tagged root (scene-placed AssetManager instances) -
		// the two are mutually exclusive by construction (SceneCodecs never
		// tags both on one entity), the explicit, enumerable boundary of
		// "what a scene save considers" (a live gameplay registry also holds
		// the player, enemies, the sun, HUD entities, physics bodies... none
		// of which are scene content).
		std::vector<entt::entity> exportOrder;
		std::unordered_map<entt::entity, int> idByEntity;
		auto assign = [&](entt::entity entity) {
			if (idByEntity.contains(entity))
				return;
			idByEntity[entity] = static_cast<int>(exportOrder.size());
			exportOrder.push_back(entity);
		};

		// Resource entities (per-object override materials + their textures)
		// are saved through the generic BuiltinCodecs ("Material"/"Texture"/
		// "Name") instead of the placement codecs - a scene manifest is the
		// same entity+component format as an asset, so "an unsaved material
		// lives in the scene" falls out of just adding its entities here.
		std::vector<entt::entity> placementOrder;
		std::unordered_map<entt::entity, bool> isResource;
		auto assignResource = [&](entt::entity entity) {
			if (entity == entt::null || !registry.valid(entity) || idByEntity.contains(entity))
				return;
			assign(entity);
			isResource[entity] = true;
		};
		auto collectOverrideResources = [&](entt::entity rootEntity) {
			for (const auto part : drk::Editors::MaterialTools::collectMeshParts(registry, rootEntity)) {
				const auto *overrideReference = registry.try_get<Materials::Components::MaterialReference>(part);
				if (!overrideReference || !registry.valid(overrideReference->materialEntity))
					continue;
				const auto *material = registry.try_get<Materials::Components::Material>(overrideReference->materialEntity);
				if (!material)
					continue;
				// Textures before the material referencing them, matching the
				// asset exporter's dependency order.
				assignResource(material->baseColorTexture);
				assignResource(material->ambientColorTexture);
				assignResource(material->diffuseColorTexture);
				assignResource(material->specularColorTexture);
				assignResource(material->normalMap);
				assignResource(material->metallicRoughnessTexture);
				assignResource(material->metallicTexture);
				assignResource(material->roughnessTexture);
				assignResource(material->ambientOcclusionTexture);
				assignResource(material->displacementTexture);
				assignResource(overrideReference->materialEntity);
			}
		};

		for (auto entity : registry.view<Components::PrefabInstance>())
			placementOrder.push_back(entity);
		for (auto entity : registry.view<Assets::Components::ModelInstance>())
			placementOrder.push_back(entity);
		for (auto entity : registry.view<drk::Editors::Components::Decal>())
			placementOrder.push_back(entity);
		for (auto entity : placementOrder)
			collectOverrideResources(entity);
		for (auto entity : placementOrder)
			assign(entity);

		std::vector<char> unusedMeshBlob;
		Assets::ComponentSaveContext saveContext{
			.registry = registry, .idByEntity = idByEntity, .meshBlob = unusedMeshBlob, .assetDirectory = sceneDirectory
		};
		const auto &sceneCodecRegistry = SceneCodecs::registry();
		const auto &builtinCodecRegistry = Assets::BuiltinCodecs::registry();

		nlohmann::json entitiesJson = nlohmann::json::array();
		for (auto entity : exportOrder) {
			// Placement roots go through the scene codecs only; resource
			// entities through the builtin codecs only (running builtin
			// codecs on a placement root would also serialize e.g. its Name,
			// leaving stray placeholder entities on load).
			const auto &codecRegistry = isResource.contains(entity) ? builtinCodecRegistry : sceneCodecRegistry;
			nlohmann::json componentsJson = nlohmann::json::array();
			for (const auto &[type, codec] : codecRegistry.all()) {
				nlohmann::json componentJson;
				if (codec.save(entity, componentJson, saveContext)) {
					componentJson["type"] = type;
					componentsJson.push_back(std::move(componentJson));
				}
			}
			nlohmann::json entityJson;
			entityJson["id"] = idByEntity.at(entity);
			entityJson["components"] = std::move(componentsJson);
			entitiesJson.push_back(std::move(entityJson));
		}

		nlohmann::json manifest;
		manifest["version"] = NativeSceneFormatVersion;
		manifest["entities"] = std::move(entitiesJson);

		std::filesystem::create_directories(sceneDirectory);
		const auto sceneName = sceneDirectory.filename().string();
		std::ofstream file(sceneDirectory / (sceneName + NativeSceneManifestExtension));
		if (!file.is_open())
			return false;
		file << manifest.dump(1, '\t');
		return true;
	}

	LoadedLevel SceneSerializer::load(entt::registry &registry,
		Prefabs::PrefabFactory &prefabFactory,
		Assets::AssetManager &assetManager,
		const std::filesystem::path &sceneDirectory,
		bool gameMode,
		drk::Editors::DecalFactory *decalFactory) {
		LoadedLevel result;
		const auto sceneName = sceneDirectory.filename().string();
		std::ifstream file(sceneDirectory / (sceneName + NativeSceneManifestExtension));
		if (!file.is_open())
			return result;
		nlohmann::json manifest;
		file >> manifest;

		const auto &entitiesJson = manifest.at("entities");

		// Pass 1: create every entity up front, keyed by file-local id - same
		// two-pass shape AssetManager/AssetExporter use.
		std::unordered_map<int, entt::entity> idToEntity;
		idToEntity.reserve(entitiesJson.size());
		for (const auto &entityJson : entitiesJson)
			idToEntity[entityJson.at("id").get<int>()] = registry.create();

		SceneLoadContext sceneContext{
			.prefabFactory = prefabFactory,
			.assetManager = assetManager,
			.gameMode = gameMode,
			.result = result,
			.decalFactory = decalFactory,
		};
		std::vector<char> unusedMeshBlob;
		Assets::ComponentLoadContext loadContext{
			.registry = registry,
			.idToEntity = idToEntity,
			.meshBlob = unusedMeshBlob,
			.assetDirectory = sceneDirectory,
			.sceneContext = &sceneContext,
		};
		const auto &codecRegistry = SceneCodecs::registry();
		const auto &builtinCodecRegistry = Assets::BuiltinCodecs::registry();

		// Pass 2: dispatch each component's JSON through its codec - scene
		// codecs first, falling back to the generic asset codecs ("Material"/
		// "Texture"/"Name": the scene-embedded override materials).
		// "PrefabPlacement"/"ModelReference"/"Decal" create their own real
		// root entity and never populate `target` (see SceneCodecs.cpp) -
		// sweep the now-permanently-empty placeholder afterwards so it
		// doesn't linger in the registry forever. Resource entities DO get
		// their components (they're not orphans), so they survive the sweep.
		for (const auto &entityJson : entitiesJson) {
			const auto target = idToEntity.at(entityJson.at("id").get<int>());
			for (const auto &componentJson : entityJson.value("components", nlohmann::json::array())) {
				const auto type = componentJson.value("type", std::string());
				const auto *codec = codecRegistry.find(type);
				if (!codec)
					codec = builtinCodecRegistry.find(type);
				if (!codec)
					throw std::runtime_error(
						"SceneSerializer: unknown component type \"" + type + "\" in \"" + sceneDirectory.string() + "\"");
				codec->load(target, componentJson, loadContext);
			}
			if (registry.orphan(target))
				registry.destroy(target);
		}
		return result;
	}

	void SceneSerializer::clear(entt::registry &registry, Assets::AssetManager &assetManager) {
		// Prefab roots: LevelSerializer::clear already handles tree
		// destruction, PointLight-by-identity parking (lights are never
		// destroyed - no GPU light-slot dealloc path exists yet), and a
		// stale-draw sweep. Reused as-is, unchanged.
		LevelSerializer::clear(registry);

		// Model-instance roots: AssetManager::destroyInstance handles the
		// NodeAnimation/Animation entities LevelSerializer's own
		// destroyPrefabTree walk can't reach (see AssetManager.hpp's doc
		// comment on destroyInstance).
		std::vector<entt::entity> modelRoots;
		for (auto entity : registry.view<Assets::Components::ModelInstance>())
			modelRoots.push_back(entity);
		for (auto entity : modelRoots)
			assetManager.destroyInstance(entity);

		// Decal roots: each owns its quad mesh/material through the standard
		// NodeMesh release hooks.
		std::vector<entt::entity> decalRoots;
		for (auto entity : registry.view<drk::Editors::Components::Decal>())
			decalRoots.push_back(entity);
		for (auto entity : decalRoots)
			drk::Editors::DecalFactory::destroy(registry, entity);

		// Model-instance teardown can also orphan SceneDraw/ShadowSceneDraw
		// entities, the same reasoning as LevelSerializer::clear's own sweep
		// (which already ran above, before this destruction) - sweep again.
		// Also sweeps AxisAlignedBoundingBoxSystem's own debug-outline draws
		// by their real reference field (see LevelSerializer.cpp's
		// destroyStaleDraws for the full story - their SceneDraw.nodeEntity
		// is never set, so it silently aliases entity 0 instead of
		// entt::null and reads as "still valid" forever).
		std::vector<entt::entity> stale;
		registry.view<Scenes::Draws::SceneDraw>().each([&](entt::entity entity, const Scenes::Draws::SceneDraw &draw) {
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
}  // namespace drk::Game::Levels
