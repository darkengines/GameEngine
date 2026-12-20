#include "AssetManager.hpp"

#define GLM_ENABLE_EXPERIMENTAL

#include <algorithm>
#include <array>
#include <fstream>
#include <glm/gtx/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_set>

#include "../Animations/Components/Animation.hpp"
#include "../Animations/Components/Bone.hpp"
#include "../Animations/Components/BoneMesh.hpp"
#include "../Animations/Components/NodeAnimation.hpp"
#include "../Animations/Components/RootBoneInstanceReference.hpp"
#include "../Animations/Components/Skinned.hpp"
#include "../Animations/Components/SkinnedMeshInstance.hpp"
#include "../Animations/Components/VertexWeight.hpp"
#include "../Animations/Components/VertexWeightInstance.hpp"
#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../Common/Components/Name.hpp"
#include "../Common/Components/ReferenceCount.hpp"
#include "../Materials/Components/Material.hpp"
#include "../Materials/Components/MaterialReference.hpp"
#include "../Meshes/Components/Mesh.hpp"
#include "../Meshes/Components/MeshResource.hpp"
#include "../Nodes/Components/Node.hpp"
#include "../Nodes/Components/NodeMesh.hpp"
#include "../Nodes/Components/NodeMeshCollection.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "ComponentCodec.hpp"
#include "Components/AnimationInstance.hpp"
#include "Components/AttachmentPoint.hpp"
#include "Components/BoneBindPose.hpp"
#include "Components/Extremity.hpp"
#include "Components/ExtremityCollection.hpp"
#include "Components/TentacleSet.hpp"
#include "NativeAssetFormat.hpp"

namespace drk::Assets {
	namespace {
		std::vector<char> readBinaryFile(const std::filesystem::path &path) {
			std::ifstream file(path, std::ios::ate | std::ios::binary);
			if (!file.is_open())
				return {};
			const auto size = file.tellg();
			std::vector<char> buffer(static_cast<size_t>(size));
			file.seekg(0);
			file.read(buffer.data(), size);
			return buffer;
		}

		glm::vec3 readVec3(const nlohmann::json &array) {
			return { array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		// Stored as [x, y, z, w] (matches glm's own accessor order), unlike
		// glm::quat's constructor which takes w first.
		glm::quat readQuatXYZW(const nlohmann::json &array) {
			return { array[3].get<float>(), array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		glm::mat4 composeModel(glm::vec3 position, glm::quat rotation, glm::vec3 scale) {
			return glm::translate(glm::identity<glm::mat4>(), position) * glm::toMat4(rotation) *
				glm::scale(glm::identity<glm::mat4>(), scale);
		}
	}  // namespace

	AssetManager::AssetManager(entt::registry &registry) : registry(registry) {
		registry.on_destroy<Nodes::Components::NodeMesh>().connect<&AssetManager::releaseMeshReference>(*this);
	}

	AssetManager::ModelDefinition AssetManager::loadFromDisk(const std::filesystem::path &assetDirectory) {
		const auto assetName = assetDirectory.filename().string();
		const auto manifestPath = assetDirectory / (assetName + NativeAssetManifestExtension);

		nlohmann::json manifest;
		{
			std::ifstream manifestFile(manifestPath);
			if (!manifestFile.is_open())
				throw std::runtime_error("AssetManager: failed to open \"" + manifestPath.string() + "\"");
			manifestFile >> manifest;
		}

		const auto meshBlobPath = assetDirectory / NativeAssetModelsDirectory / (assetName + NativeAssetMeshBinExtension);
		const auto meshBlob = readBinaryFile(meshBlobPath);
		const auto &entitiesJson = manifest.at("entities");

		// Pass 1: create every entity up front, keyed by its file-local id,
		// so any component below can reference any other entity in the file
		// regardless of where in the array it appears.
		std::unordered_map<int, entt::entity> idToEntity;
		idToEntity.reserve(entitiesJson.size());
		for (const auto &entityJson : entitiesJson)
			idToEntity[entityJson.at("id").get<int>()] = registry.create();

		ComponentLoadContext context{
			.registry = registry, .idToEntity = idToEntity, .meshBlob = meshBlob, .assetDirectory = assetDirectory
		};
		const auto &codecRegistry = BuiltinCodecs::registry();

		// Pass 2: dispatch each component's JSON through its registered
		// codec, in file order - the only load-order dependency this format
		// relies on is that a bone's "Bone" component is loaded before any
		// "BoneMesh" referencing it (see BuiltinCodecs.cpp), which
		// AssetExporter's write order (bones, then boneMeshes) guarantees.
		for (const auto &entityJson : entitiesJson) {
			const auto target = idToEntity.at(entityJson.at("id").get<int>());
			for (const auto &componentJson : entityJson.value("components", nlohmann::json::array())) {
				const auto type = componentJson.value("type", std::string());
				const auto *codec = codecRegistry.find(type);
				if (!codec)
					throw std::runtime_error(
						"AssetManager: unknown component type \"" + type + "\" in \"" + manifestPath.string() + "\"");
				codec->load(target, componentJson, context);
			}
		}

		ModelDefinition definition;
		for (const auto &entityJson : entitiesJson) {
			const auto entity = idToEntity.at(entityJson.at("id").get<int>());
			if (registry.all_of<Meshes::Components::MeshResource>(entity))
				definition.meshEntities.push_back(entity);
			if (registry.all_of<Components::BoneBindPose>(entity))
				definition.boneEntities.push_back(entity);
			if (registry.all_of<Animations::Components::BoneMesh>(entity))
				definition.boneMeshEntities.push_back(entity);
			if (registry.all_of<Components::Extremity>(entity))
				definition.extremityEntities.push_back(entity);
			if (registry.all_of<Components::AttachmentPoint>(entity))
				definition.attachmentPointEntities.push_back(entity);
			if (registry.all_of<Components::TentacleSet>(entity))
				definition.tentacleSetEntities.push_back(entity);
		}

		// Animation clips: one file per clip, bones referenced by name
		// (resolved against the bone entities just created) rather than
		// file-local id, since a clip file is meant to be independently
		// readable/shareable outside any one character's manifest.
		std::unordered_map<std::string, entt::entity> boneEntityByName;
		for (auto boneEntity : definition.boneEntities)
			if (registry.all_of<Common::Components::Name>(boneEntity))
				boneEntityByName[registry.get<Common::Components::Name>(boneEntity).name] = boneEntity;

		for (const auto &clipPathJson : manifest.value("animations", nlohmann::json::array())) {
			const auto clipPath = assetDirectory / clipPathJson.get<std::string>();
			std::ifstream clipFile(clipPath);
			if (!clipFile.is_open())
				throw std::runtime_error("AssetManager: failed to open \"" + clipPath.string() + "\"");
			nlohmann::json clipJson;
			clipFile >> clipJson;

			AnimationClipDef clip{
				.name = clipJson.value("name", std::string()),
				.description = clipJson.value("description", std::string()),
				.duration = clipJson.value("duration", 0.0),
				.ticksPerSecond = clipJson.value("ticksPerSecond", 25.0),
			};
			for (const auto &channelJson : clipJson.value("channels", nlohmann::json::array())) {
				const auto boneNameEntry = boneEntityByName.find(channelJson.value("boneName", std::string()));
				if (boneNameEntry == boneEntityByName.end())
					continue;
				AnimationChannelDef channel{
					.boneEntity = boneNameEntry->second,
					.preState = static_cast<Animations::Components::AnimationBehavior>(channelJson.value("preState", 0)),
					.postState = static_cast<Animations::Components::AnimationBehavior>(channelJson.value("postState", 0)),
				};
				for (const auto &keyJson : channelJson.value("positionKeys", nlohmann::json::array()))
					channel.positionKeys.push_back({ keyJson.value("time", 0.0), readVec3(keyJson["value"]) });
				for (const auto &keyJson : channelJson.value("scalingKeys", nlohmann::json::array()))
					channel.scalingKeys.push_back({ keyJson.value("time", 0.0), readVec3(keyJson["value"]) });
				for (const auto &keyJson : channelJson.value("rotationKeys", nlohmann::json::array()))
					channel.rotationKeys.push_back({ keyJson.value("time", 0.0), readQuatXYZW(keyJson["value"]) });
				clip.channels.push_back(std::move(channel));
			}
			definition.animationClips.push_back(std::move(clip));
		}

		return definition;
	}

	const AssetManager::ModelDefinition &AssetManager::loadModel(const std::filesystem::path &assetDirectory) {
		const auto key = assetDirectory.string();
		auto cached = modelCache.find(key);
		if (cached != modelCache.end()) {
			for (auto meshEntity : cached->second.meshEntities)
				registry.get<Common::Components::ReferenceCount>(meshEntity).count++;
			return cached->second;
		}
		auto [inserted, didInsert] = modelCache.emplace(key, loadFromDisk(assetDirectory));
		return inserted->second;
	}

	const AssetManager::ModelDefinition *AssetManager::findLoadedModel(const std::filesystem::path &assetDirectory) const {
		auto cached = modelCache.find(assetDirectory.string());
		return cached != modelCache.end() ? &cached->second : nullptr;
	}

	entt::entity AssetManager::instantiate(const std::filesystem::path &assetDirectory,
		glm::vec3 position,
		glm::quat rotation,
		glm::vec3 scale,
		bool includeAnimations) {
		const auto &definition = loadModel(assetDirectory);

		auto nodeEntity = registry.create();
		Nodes::Components::Node rootNode{};

		// Bone instances: the moving, per-instance half of skinning. The
		// definition layer (BoneBindPose/Bone/BoneMesh/animation clips,
		// loaded once, cached by directory) never changes; every pooled
		// instance needs its own bone nodes because AnimationSystem (or a
		// procedural system) writes results directly onto a specific node's
		// Spatial<Relative> each frame. Topmost bones are parented under the
		// instance's own root node purely for scene-graph bookkeeping -
		// BoneSpatialSystem's world-bone-space chain only ever walks
		// bone-to-bone via RootBoneInstanceReference, never through this
		// root.
		std::unordered_map<entt::entity, entt::entity> boneInstanceByDefinition;
		boneInstanceByDefinition.reserve(definition.boneEntities.size());
		for (auto boneDefEntity : definition.boneEntities) {
			const auto &bindPose = registry.get<Components::BoneBindPose>(boneDefEntity);
			auto boneInstanceEntity = registry.create();
			const auto parentInstanceEntity = bindPose.parentBoneEntity != entt::null
				? boneInstanceByDefinition.at(bindPose.parentBoneEntity)
				: nodeEntity;

			const auto name = registry.all_of<Common::Components::Name>(boneDefEntity)
				? registry.get<Common::Components::Name>(boneDefEntity).name
				: std::string();
			registry.emplace<Common::Components::Name>(boneInstanceEntity, name);
			registry.emplace<Nodes::Components::Node>(boneInstanceEntity, Nodes::Components::Node{ .parent = parentInstanceEntity });
			if (bindPose.parentBoneEntity != entt::null)
				registry.get<Nodes::Components::Node>(parentInstanceEntity).children.push_back(boneInstanceEntity);
			else
				rootNode.children.push_back(boneInstanceEntity);

			const auto localModel = composeModel(bindPose.position, bindPose.rotation, bindPose.scale);
			Spatials::Components::Spatial<Spatials::Components::Relative> relative{
				.position = glm::vec4(bindPose.position, 1.0f), .rotation = bindPose.rotation,
				.scale = glm::vec4(bindPose.scale, 0.0f), .model = localModel,
			};
			registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(boneInstanceEntity, relative);
			registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(boneInstanceEntity,
				Spatials::Components::Spatial<Spatials::Components::Absolute>{
					.position = relative.position, .rotation = relative.rotation, .scale = relative.scale, .model = localModel });
			registry.emplace<Spatials::Components::Spatial<Animations::Components::Bone>>(boneInstanceEntity,
				Spatials::Components::Spatial<Animations::Components::Bone>{
					.position = relative.position, .rotation = relative.rotation, .scale = relative.scale, .model = localModel });
			// BoneSpatialSystem only checks this for null vs non-null (see
			// its propagateChanges) - self-reference is a convenient
			// always-valid placeholder for "has a bone parent."
			registry.emplace<Animations::Components::RootBoneInstanceReference>(
				boneInstanceEntity, bindPose.parentBoneEntity != entt::null ? boneInstanceEntity : entt::entity{ entt::null });

			boneInstanceByDefinition[boneDefEntity] = boneInstanceEntity;
		}

		// Extremity instance collection: lets a per-instance behavior (e.g.
		// a procedural leg IK system) find this specific instance's tagged
		// bones without a registry-wide view mixing every pooled instance
		// together - mirrors NodeMeshCollection's role for meshes.
		if (!definition.extremityEntities.empty()) {
			Components::ExtremityCollection extremityCollection;
			for (auto extremityDefEntity : definition.extremityEntities) {
				const auto boneInstanceEntity = boneInstanceByDefinition.at(extremityDefEntity);
				registry.emplace<Components::Extremity>(boneInstanceEntity, registry.get<Components::Extremity>(extremityDefEntity));
				extremityCollection.extremityBoneEntities.push_back(boneInstanceEntity);
			}
			registry.emplace<Components::ExtremityCollection>(nodeEntity, std::move(extremityCollection));
		}

		Nodes::Components::NodeMeshCollection collection;
		for (auto meshEntity : definition.meshEntities) {
			auto nodeMeshEntity = registry.create();
			registry.emplace<Nodes::Components::NodeMesh>(nodeMeshEntity,
				Nodes::Components::NodeMesh{ .nodeEntity = nodeEntity, .meshEntity = meshEntity });
			const auto &meshResource = registry.get<Meshes::Components::MeshResource>(meshEntity);
			registry.emplace<Meshes::Components::Mesh>(nodeMeshEntity, meshResource.hasTangent, meshResource.hasBitTangent);
			registry.emplace<BoundingVolumes::Components::AxisAlignedBoundingBox>(
				nodeMeshEntity, registry.get<BoundingVolumes::Components::AxisAlignedBoundingBox>(meshEntity));
			collection.nodeMeshes.push_back(nodeMeshEntity);

			std::vector<Animations::Components::VertexWeightInstance> skinnedVertices;
			for (auto boneMeshDefEntity : definition.boneMeshEntities) {
				const auto &boneMesh = registry.get<Animations::Components::BoneMesh>(boneMeshDefEntity);
				if (boneMesh.skinnedMeshEntity != meshEntity)
					continue;
				for (const auto &vertexWeight : boneMesh.vertexWeights)
					skinnedVertices.emplace_back(vertexWeight.vertexIndex,
						vertexWeight.weight,
						boneInstanceByDefinition.at(boneMesh.boneEntity),
						boneMeshDefEntity);
			}
			if (!skinnedVertices.empty()) {
				// Grouping by vertexIndex into contiguous SkinnedVertexRanges
				// mirrors AssimpLoader::postProcessSkinnedMeshes.
				std::sort(skinnedVertices.begin(), skinnedVertices.end(),
					[](const auto &left, const auto &right) { return left.vertexIndex < right.vertexIndex; });
				std::vector<Animations::Components::SkinnedVertexRange> ranges;
				uint32_t weightOffset = 0;
				for (const auto &vertexWeightInstance : skinnedVertices) {
					if (ranges.empty() || ranges.back().vertexIndex != vertexWeightInstance.vertexIndex)
						ranges.push_back({ vertexWeightInstance.vertexIndex, weightOffset, 0 });
					ranges.back().weightCount++;
					weightOffset++;
				}
				registry.emplace<Animations::Components::Skinned>(nodeMeshEntity);
				registry.emplace<Animations::Components::SkinnedMeshInstance>(
					nodeMeshEntity, std::move(ranges), std::move(skinnedVertices));
			}
		}
		registry.emplace<Nodes::Components::NodeMeshCollection>(nodeEntity, std::move(collection));

		// Per-instance animation-channel entities: NodeAnimation targets one
		// specific bone-instance node and owns its own keyframe arrays, so
		// these are never shared across instances, only the clip's
		// duration/ticksPerSecond/keyframes (definition.animationClips) are.
		// Skipped entirely when includeAnimations is false (a procedural
		// system drives every bone instead - mixing baked + procedural would
		// have whichever runs last each frame clobber the other).
		// Every created Animation entity is collected into AnimationInstance
		// on the root node - mirrors the ExtremityCollection pattern just
		// above - so the editor's Animations panel can go from a selected
		// root to its list of clips.
		if (includeAnimations && !definition.animationClips.empty()) {
			Components::AnimationInstance animationInstance;
			for (const auto &clip : definition.animationClips) {
				auto animationEntity = registry.create();
				registry.emplace<Common::Components::Name>(animationEntity, clip.name);
				registry.emplace<Animations::Components::Animation>(animationEntity,
					Animations::Components::Animation{ .start = 0.0, .duration = clip.duration, .ticksPerSecond = clip.ticksPerSecond });
				animationInstance.animationEntities.push_back(animationEntity);

				for (const auto &channel : clip.channels) {
					const auto boneInstanceEntry = boneInstanceByDefinition.find(channel.boneEntity);
					if (boneInstanceEntry == boneInstanceByDefinition.end())
						continue;
					auto nodeAnimationEntity = registry.create();
					registry.emplace<Animations::Components::NodeAnimation>(nodeAnimationEntity,
						Animations::Components::NodeAnimation{
							.nodeEntity = boneInstanceEntry->second,
							.animationEntity = animationEntity,
							.preState = channel.preState,
							.postState = channel.postState,
							.positionKeys = channel.positionKeys,
							.scalingKeys = channel.scalingKeys,
							.rotationKeys = channel.rotationKeys,
						});
				}
			}
			registry.emplace<Components::AnimationInstance>(nodeEntity, std::move(animationInstance));
		}

		registry.emplace<Nodes::Components::Node>(nodeEntity, std::move(rootNode));
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Relative>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(scale, 0.0f) });
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Absolute>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(scale, 0.0f) });
		return nodeEntity;
	}

	void AssetManager::releaseMeshReference(entt::registry &registry, entt::entity nodeMeshEntity) {
		// entt fires on_destroy before the component is actually removed, so
		// the NodeMesh being torn down is still readable here.
		const auto meshEntity = registry.get<Nodes::Components::NodeMesh>(nodeMeshEntity).meshEntity;
		if (!registry.valid(meshEntity) || !registry.all_of<Common::Components::ReferenceCount>(meshEntity))
			return;

		auto &meshReferenceCount = registry.get<Common::Components::ReferenceCount>(meshEntity);
		if (--meshReferenceCount.count > 0)
			return;

		if (const auto *materialReference = registry.try_get<Materials::Components::MaterialReference>(meshEntity)) {
			const auto materialEntity = materialReference->materialEntity;
			if (registry.valid(materialEntity) && registry.all_of<Common::Components::ReferenceCount>(materialEntity)) {
				auto &materialReferenceCount = registry.get<Common::Components::ReferenceCount>(materialEntity);
				if (--materialReferenceCount.count == 0) {
					// Release the material's own texture references before
					// destroying it - a texture entity may be shared by more
					// than one material within the same asset, so it only
					// gets destroyed once nothing points at it anymore.
					if (const auto *material = registry.try_get<Materials::Components::Material>(materialEntity)) {
						const std::array<entt::entity, 10> textureEntities{
							material->baseColorTexture,
							material->ambientColorTexture,
							material->diffuseColorTexture,
							material->specularColorTexture,
							material->normalMap,
							material->metallicRoughnessTexture,
							material->metallicTexture,
							material->roughnessTexture,
							material->ambientOcclusionTexture,
							material->displacementTexture,
						};
						for (auto textureEntity : textureEntities) {
							if (textureEntity == entt::null || !registry.valid(textureEntity) ||
								!registry.all_of<Common::Components::ReferenceCount>(textureEntity))
								continue;
							auto &textureReferenceCount = registry.get<Common::Components::ReferenceCount>(textureEntity);
							if (--textureReferenceCount.count == 0)
								registry.destroy(textureEntity);
						}
					}
					registry.destroy(materialEntity);
				}
			}
		}

		for (auto &[path, definition] : modelCache)
			std::erase(definition.meshEntities, meshEntity);
		registry.destroy(meshEntity);
	}

	void AssetManager::destroyInstance(entt::entity rootEntity) {
		if (!registry.valid(rootEntity))
			return;

		// The node subtree (root + every recursive Node.children) - the same
		// walk LevelSerializer's destroyPrefabTree uses for prefab roots,
		// covers bone-instance nodes and the root itself, but NOT
		// NodeMesh/NodeAnimation entities (neither is a scene-graph child).
		std::vector<entt::entity> subtree{ rootEntity };
		for (size_t i = 0; i < subtree.size(); i++) {
			if (const auto *node = registry.try_get<Nodes::Components::Node>(subtree[i]))
				subtree.insert(subtree.end(), node->children.begin(), node->children.end());
		}
		std::unordered_set<entt::entity> subtreeSet(subtree.begin(), subtree.end());

		// NodeAnimation entities reference their target bone via .nodeEntity,
		// not a parent/child edge, so they're invisible to the walk above -
		// find them explicitly. Animation clips are never shared across
		// instantiate() calls, so every Animation entity referenced by a
		// matching NodeAnimation belongs solely to this instance and is safe
		// to destroy alongside it.
		std::vector<entt::entity> nodeAnimationsToDestroy;
		std::unordered_set<entt::entity> animationsToDestroy;
		for (auto nodeAnimationEntity : registry.view<Animations::Components::NodeAnimation>()) {
			const auto &nodeAnimation = registry.get<Animations::Components::NodeAnimation>(nodeAnimationEntity);
			if (!subtreeSet.contains(nodeAnimation.nodeEntity))
				continue;
			nodeAnimationsToDestroy.push_back(nodeAnimationEntity);
			if (nodeAnimation.animationEntity != entt::null)
				animationsToDestroy.insert(nodeAnimation.animationEntity);
		}
		for (auto entity : nodeAnimationsToDestroy)
			registry.destroy(entity);
		for (auto entity : animationsToDestroy)
			registry.destroy(entity);

		// NodeMesh instances: destroying these fires releaseMeshReference's
		// existing on_destroy<NodeMesh> hook exactly as on any other NodeMesh
		// destroy, cascading into the shared mesh/material/texture refcounts.
		if (const auto *collection = registry.try_get<Nodes::Components::NodeMeshCollection>(rootEntity)) {
			for (auto nodeMeshEntity : collection->nodeMeshes)
				registry.destroy(nodeMeshEntity);
		}

		for (auto entity : subtree)
			registry.destroy(entity);
	}
}  // namespace drk::Assets
