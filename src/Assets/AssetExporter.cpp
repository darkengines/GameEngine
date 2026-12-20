#include "AssetExporter.hpp"

#include <cctype>
#include <cstdint>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <unordered_map>

#include "../Animations/Components/Animation.hpp"
#include "../Animations/Components/Bone.hpp"
#include "../Animations/Components/BoneMesh.hpp"
#include "../Animations/Components/NodeAnimation.hpp"
#include "../Animations/Components/RootBoneInstanceReference.hpp"
#include "../Common/Components/Name.hpp"
#include "../Meshes/Components/MeshResource.hpp"
#include "../Nodes/Components/Node.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "../Textures/ImageInfo.hpp"
#include <meshoptimizer.h>
#include "ComponentCodec.hpp"
#include "Components/AttachmentPoint.hpp"
#include "Components/BoneBindPose.hpp"
#include "Components/Extremity.hpp"
#include "Components/TentacleSet.hpp"
#include "NativeAssetFormat.hpp"

namespace drk::Assets {
	namespace {
		// Substitutes "{n}" in a TentacleSetConfig::boneNamePattern with an
		// integer (e.g. "tentacle{n}_foot" + 2 -> "tentacle2_foot").
		std::string substituteIndex(const std::string &pattern, int index) {
			const auto placeholder = pattern.find("{n}");
			if (placeholder == std::string::npos)
				return pattern;
			return pattern.substr(0, placeholder) + std::to_string(index) + pattern.substr(placeholder + 3);
		}

		// Appends a simplified-LOD chain to the mesh: LOD0 = the original
		// index set (untouched), then up to 3 coarser levels at ~50/25/12.5%
		// of the original index count, each an index set over the SAME vertex
		// array (meshopt_simplify never rewrites vertices - that is what
		// keeps this non-destructive). Levels that stop making progress
		// (tiny meshes, simplification refusing to go below the error bound)
		// are dropped; a mesh that gains nothing keeps an empty chain and
		// renders exactly as before.
		void generateLodChain(Meshes::Components::MeshResource &mesh) {
			if (!mesh.lods.empty() || mesh.indices.size() < 3 * 64 || mesh.vertices.empty())
				return;
			const std::vector<Meshes::VertexIndex> baseIndices = mesh.indices;
			mesh.lods.push_back({ 0u, static_cast<uint32_t>(baseIndices.size()), 0.0f });

			constexpr float targetFractions[] = { 0.5f, 0.25f, 0.125f };
			size_t previousCount = baseIndices.size();
			for (const float fraction : targetFractions) {
				const size_t targetCount =
					std::max<size_t>((static_cast<size_t>(baseIndices.size() * fraction) / 3) * 3, 3 * 32);
				if (targetCount >= previousCount)
					break;
				std::vector<Meshes::VertexIndex> simplified(baseIndices.size());
				float resultError = 0.0f;
				const size_t writtenCount = meshopt_simplify(simplified.data(),
					baseIndices.data(),
					baseIndices.size(),
					&mesh.vertices[0].position.x,
					mesh.vertices.size(),
					sizeof(Meshes::Vertex),
					targetCount,
					0.05f,
					0,
					&resultError);
				if (writtenCount == 0 || writtenCount >= previousCount)
					break;
				mesh.lods.push_back(
					{ static_cast<uint32_t>(mesh.indices.size()), static_cast<uint32_t>(writtenCount), resultError });
				mesh.indices.insert(mesh.indices.end(), simplified.begin(), simplified.begin() + writtenCount);
				previousCount = writtenCount;
			}
			if (mesh.lods.size() == 1)
				mesh.lods.clear();  // nothing gained - keep the plain single-LOD shape
		}
	}  // namespace

	void AssetExporter::exportAsset(const Loaders::AssimpLoader &assimpLoader,
		const std::filesystem::path &sourcePath,
		const std::filesystem::path &outputDirectory,
		const ImportConfig *importConfig) {
		// A scratch registry, not the caller's live one: the entities
		// Assimp (plus ImportConfig application, below) produce here are
		// only a staging area for the export and would otherwise need to be
		// torn down by hand afterwards.
		entt::registry scratchRegistry;
		auto loadResult = assimpLoader.Load(sourcePath, scratchRegistry);

		// LOD chain generation - strictly non-destructive: the vertex array
		// is never touched and LOD0 keeps the original index set verbatim;
		// coarser levels are additional index sets appended behind it
		// (meshopt_simplify only ever drops/reorders indices). Re-exporting
		// the source regenerates everything, so nothing original is lost.
		for (auto meshEntity : scratchRegistry.view<Meshes::Components::MeshResource>())
			generateLodChain(scratchRegistry.get<Meshes::Components::MeshResource>(meshEntity));

		// Skeleton topology: every scene node AssimpLoader tagged as a bone
		// instance (RootBoneInstanceReference present) is a bone, ordered
		// parent-first (topological) so a bone's own "Bone" component is
		// always loaded before anything ("BoneMesh") that references it -
		// see BuiltinCodecs.cpp's BoneMesh codec.
		struct BoneNodeInfo {
			entt::entity nodeEntity;
			std::string name;
			entt::entity parentBoneNode;
		};
		std::vector<BoneNodeInfo> boneNodes;
		{
			auto boneNodeView = scratchRegistry.view<Animations::Components::RootBoneInstanceReference,
				Common::Components::Name,
				Nodes::Components::Node>();
			for (auto nodeEntity : boneNodeView) {
				auto parentBoneNode = entt::entity{ entt::null };
				auto current = scratchRegistry.get<Nodes::Components::Node>(nodeEntity).parent;
				while (current != entt::null) {
					if (scratchRegistry.all_of<Animations::Components::RootBoneInstanceReference>(current)) {
						parentBoneNode = current;
						break;
					}
					current = scratchRegistry.get<Nodes::Components::Node>(current).parent;
				}
				boneNodes.push_back(
					{ nodeEntity, scratchRegistry.get<Common::Components::Name>(nodeEntity).name, parentBoneNode });
			}
		}

		std::vector<entt::entity> orderedBoneNodes;
		std::unordered_map<std::string, entt::entity> boneEntityByName;
		{
			std::unordered_map<entt::entity, entt::entity> parentBoneNodeByNode;
			for (const auto &info : boneNodes)
				parentBoneNodeByNode[info.nodeEntity] = info.parentBoneNode;

			std::unordered_map<entt::entity, bool> placed;
			bool progress = true;
			while (orderedBoneNodes.size() < boneNodes.size() && progress) {
				progress = false;
				for (const auto &info : boneNodes) {
					if (placed.contains(info.nodeEntity))
						continue;
					if (info.parentBoneNode == entt::null || placed.contains(info.parentBoneNode)) {
						placed[info.nodeEntity] = true;
						orderedBoneNodes.push_back(info.nodeEntity);
						boneEntityByName[info.name] = info.nodeEntity;
						progress = true;
					}
				}
			}

			// AssimpLoader's bone nodes carry Spatial<Relative>/Node.parent
			// (live scene-graph shape), not the BoneBindPose the "Bone"
			// codec's save() reads (see BuiltinCodecs.cpp) - that component
			// only otherwise exists on the *load* side (AssetManager reading
			// a v2 file back). Pre-tagging it here, using the nearest-bone-
			// ancestor already resolved above (skipping any non-bone nodes
			// in between, same as v1's exporter), makes the codec fully
			// symmetric: both load and save only ever deal in BoneBindPose.
			for (auto boneEntity : orderedBoneNodes) {
				const auto &spatial =
					scratchRegistry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(boneEntity);
				scratchRegistry.emplace<Components::BoneBindPose>(boneEntity,
					Components::BoneBindPose{
						.parentBoneEntity = parentBoneNodeByNode.at(boneEntity),
						.position = glm::vec3(spatial.position),
						.rotation = spatial.rotation,
						.scale = glm::vec3(spatial.scale),
					});
			}
		}

		// BoneMesh.boneEntity (set by AssimpLoader's loadMeshes) points at a
		// mesh-side bone entity distinct from the scene-graph bone *node*
		// entity above (orderedBoneNodes/boneEntityByName) - the two only
		// share a Name. Retarget to the node entity here, once, so the
		// generic "BoneMesh" codec (see BuiltinCodecs.cpp) can resolve it
		// through the same idByEntity map as everything else instead of
		// needing its own name-matching pass.
		for (auto boneMeshEntity : scratchRegistry.view<Animations::Components::BoneMesh>()) {
			auto &boneMesh = scratchRegistry.get<Animations::Components::BoneMesh>(boneMeshEntity);
			const auto boneName = scratchRegistry.get<Common::Components::Name>(boneMesh.boneEntity).name;
			const auto boneNodeEntry = boneEntityByName.find(boneName);
			if (boneNodeEntry != boneEntityByName.end())
				boneMesh.boneEntity = boneNodeEntry->second;
		}

		// ImportConfig application: tags Extremity directly on the matching
		// bone node (a property of the bone itself), and creates fresh
		// scratch entities for AttachmentPoint/TentacleSet (named things
		// that reference a bone, not bones themselves).
		std::vector<entt::entity> attachmentPointEntities;
		std::vector<entt::entity> tentacleSetEntities;
		auto resolveBoneOrThrow = [&](const std::string &boneName) {
			const auto found = boneEntityByName.find(boneName);
			if (found == boneEntityByName.end())
				throw std::runtime_error("AssetExporter: import config references unknown bone \"" + boneName + "\"");
			return found->second;
		};
		if (importConfig) {
			for (const auto &extremityConfig : importConfig->extremities)
				scratchRegistry.emplace<Components::Extremity>(resolveBoneOrThrow(extremityConfig.boneName),
					Components::Extremity{ .chainLength = extremityConfig.chainLength,
						.role = extremityConfig.role,
						.solverMode = extremityConfig.solverMode });

			for (const auto &tentacleSetConfig : importConfig->tentacleSets) {
				Components::TentacleSet tentacleSet;
				for (int i = 0; i < tentacleSetConfig.count; i++) {
					const auto boneEntity = resolveBoneOrThrow(substituteIndex(tentacleSetConfig.boneNamePattern, i));
					scratchRegistry.emplace<Components::Extremity>(boneEntity,
						Components::Extremity{ .chainLength = tentacleSetConfig.chainLength,
							.role = tentacleSetConfig.role,
							.solverMode = tentacleSetConfig.solverMode });
					tentacleSet.memberEntities.push_back(boneEntity);
				}
				auto tentacleSetEntity = scratchRegistry.create();
				scratchRegistry.emplace<Common::Components::Name>(tentacleSetEntity, tentacleSetConfig.name);
				scratchRegistry.emplace<Components::TentacleSet>(tentacleSetEntity, std::move(tentacleSet));
				tentacleSetEntities.push_back(tentacleSetEntity);
			}

			for (const auto &attachmentPointConfig : importConfig->attachmentPoints) {
				auto attachmentPointEntity = scratchRegistry.create();
				scratchRegistry.emplace<Common::Components::Name>(attachmentPointEntity, attachmentPointConfig.name);
				scratchRegistry.emplace<Components::AttachmentPoint>(attachmentPointEntity,
					Components::AttachmentPoint{ .boneEntity = resolveBoneOrThrow(attachmentPointConfig.boneName) });
				attachmentPointEntities.push_back(attachmentPointEntity);
			}
		}

		// File-local id assignment, in dependency order (bones before
		// boneMeshes is the only order this format's loader relies on - see
		// BuiltinCodecs.cpp). Every other exportable entity may appear in
		// any order.
		std::vector<entt::entity> exportOrder;
		std::unordered_map<entt::entity, int> idByEntity;
		auto assign = [&](entt::entity entity) {
			if (idByEntity.contains(entity))
				return;
			idByEntity[entity] = static_cast<int>(exportOrder.size());
			exportOrder.push_back(entity);
		};
		for (auto entity : scratchRegistry.view<Textures::ImageInfo>())
			assign(entity);
		for (const auto &[aiMaterialIndex, materialEntity] : loadResult.materialIdEntityMap)
			assign(materialEntity);
		for (const auto &[aiMeshIndex, meshEntity] : loadResult.meshIdEntityMap)
			assign(meshEntity);
		for (auto boneEntity : orderedBoneNodes)
			assign(boneEntity);
		for (auto entity : scratchRegistry.view<Animations::Components::BoneMesh>())
			assign(entity);
		for (auto entity : attachmentPointEntities)
			assign(entity);
		for (auto entity : tentacleSetEntities)
			assign(entity);

		// Component dispatch: every registered codec is tried against every
		// exportable entity - whichever return true get appended. Fully
		// generic - a new component type only needs a new codec, never a
		// change here (including "Name", which every entity above may or
		// may not carry).
		std::vector<char> meshBlob;
		nlohmann::json entitiesJson = nlohmann::json::array();
		ComponentSaveContext saveContext{
			.registry = scratchRegistry, .idByEntity = idByEntity, .meshBlob = meshBlob, .assetDirectory = outputDirectory
		};
		const auto &codecRegistry = BuiltinCodecs::registry();
		for (auto entity : exportOrder) {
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

		// Animation clips: one file per Animation entity, bones referenced
		// by name (not file-local id - a clip file is meant to be
		// independently readable/shareable outside this one manifest).
		nlohmann::json animationPathsJson = nlohmann::json::array();
		if (!orderedBoneNodes.empty()) {
			const auto animationsDirectory = outputDirectory / NativeAssetAnimationsDirectory;
			scratchRegistry.view<Animations::Components::Animation>().each(
				[&](entt::entity animationEntity, const Animations::Components::Animation &animation) {
					const auto clipName = scratchRegistry.all_of<Common::Components::Name>(animationEntity)
						? scratchRegistry.get<Common::Components::Name>(animationEntity).name
						: ("clip_" + std::to_string(entt::to_integral(animationEntity)));

					nlohmann::json clipJson;
					clipJson["name"] = clipName;
					clipJson["description"] = "";
					clipJson["duration"] = animation.duration;
					clipJson["ticksPerSecond"] = animation.ticksPerSecond;

					nlohmann::json channelsJson = nlohmann::json::array();
					scratchRegistry.view<Animations::Components::NodeAnimation>().each(
						[&](entt::entity, const Animations::Components::NodeAnimation &nodeAnimation) {
							if (nodeAnimation.animationEntity != animationEntity || nodeAnimation.nodeEntity == entt::null)
								return;
							if (!scratchRegistry.all_of<Common::Components::Name>(nodeAnimation.nodeEntity))
								return;
							const auto boneName = scratchRegistry.get<Common::Components::Name>(nodeAnimation.nodeEntity).name;
							if (!boneEntityByName.contains(boneName))
								return;

							nlohmann::json channelJson;
							channelJson["boneName"] = boneName;
							channelJson["preState"] = static_cast<int>(nodeAnimation.preState);
							channelJson["postState"] = static_cast<int>(nodeAnimation.postState);

							nlohmann::json positionKeysJson = nlohmann::json::array();
							for (const auto &key : nodeAnimation.positionKeys)
								positionKeysJson.push_back(
									{ { "time", key.time }, { "value", { key.vector.x, key.vector.y, key.vector.z } } });
							channelJson["positionKeys"] = std::move(positionKeysJson);

							nlohmann::json scalingKeysJson = nlohmann::json::array();
							for (const auto &key : nodeAnimation.scalingKeys)
								scalingKeysJson.push_back(
									{ { "time", key.time }, { "value", { key.vector.x, key.vector.y, key.vector.z } } });
							channelJson["scalingKeys"] = std::move(scalingKeysJson);

							nlohmann::json rotationKeysJson = nlohmann::json::array();
							for (const auto &key : nodeAnimation.rotationKeys)
								rotationKeysJson.push_back({ { "time", key.time },
									{ "value", { key.quat.x, key.quat.y, key.quat.z, key.quat.w } } });
							channelJson["rotationKeys"] = std::move(rotationKeysJson);

							channelsJson.push_back(std::move(channelJson));
						});
					clipJson["channels"] = std::move(channelsJson);

					std::string sanitizedName = clipName;
					for (auto &c : sanitizedName)
						if (!std::isalnum(static_cast<unsigned char>(c)))
							c = '_';
					const auto clipFileName = (sanitizedName.empty() ? std::string("clip") : sanitizedName) + ".json";
					std::filesystem::create_directories(animationsDirectory);
					std::ofstream clipFile(animationsDirectory / clipFileName);
					clipFile << clipJson.dump(1, '\t');

					animationPathsJson.push_back(
						(std::filesystem::path(NativeAssetAnimationsDirectory) / clipFileName).generic_string());
				});
		}

		nlohmann::json manifest;
		manifest["version"] = NativeAssetFormatVersion;
		manifest["sourcePath"] = sourcePath.string();
		manifest["entities"] = std::move(entitiesJson);
		manifest["animations"] = std::move(animationPathsJson);

		std::filesystem::create_directories(outputDirectory);
		const auto assetName = outputDirectory.filename().string();

		std::ofstream manifestFile(outputDirectory / (assetName + NativeAssetManifestExtension));
		manifestFile << manifest.dump(1, '\t');

		const auto modelsDirectory = outputDirectory / NativeAssetModelsDirectory;
		std::filesystem::create_directories(modelsDirectory);
		std::ofstream meshBinFile(modelsDirectory / (assetName + NativeAssetMeshBinExtension), std::ios::binary);
		meshBinFile.write(meshBlob.data(), static_cast<std::streamsize>(meshBlob.size()));
	}
}  // namespace drk::Assets
