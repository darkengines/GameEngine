#include "ComponentCodec.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <cctype>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>
#include <stb_image_write.h>

#include "../Animations/Components/Bone.hpp"
#include "../Animations/Components/BoneMesh.hpp"
#include "../Animations/Components/VertexWeight.hpp"
#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../Common/Components/Name.hpp"
#include "../Common/Components/ReferenceCount.hpp"
#include "../Materials/Components/Material.hpp"
#include "../Materials/Components/MaterialReference.hpp"
#include "../Meshes/Components/MeshResource.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "../Textures/ImageInfo.hpp"
#include "Components/AttachmentPoint.hpp"
#include "Components/BoneBindPose.hpp"
#include "Components/Extremity.hpp"
#include "Components/TentacleSet.hpp"
#include "NativeAssetFormat.hpp"

namespace drk::Assets::BuiltinCodecs {
	namespace {
		glm::vec3 readVec3(const nlohmann::json &array) {
			return { array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		glm::vec4 readVec4(const nlohmann::json &array) {
			return { array[0].get<float>(), array[1].get<float>(), array[2].get<float>(), array[3].get<float>() };
		}

		// Stored as [x, y, z, w] (matches glm::quat's own accessor order),
		// unlike glm::quat's constructor which takes w first.
		glm::quat readQuatXYZW(const nlohmann::json &array) {
			return { array[3].get<float>(), array[0].get<float>(), array[1].get<float>(), array[2].get<float>() };
		}

		glm::mat4 composeModel(glm::vec3 position, glm::quat rotation, glm::vec3 scale) {
			return glm::translate(glm::identity<glm::mat4>(), position) * glm::toMat4(rotation) *
				glm::scale(glm::identity<glm::mat4>(), scale);
		}

		nlohmann::json vec3Json(const glm::vec3 &v) { return { v.x, v.y, v.z }; }
		nlohmann::json vec4Json(const glm::vec4 &v) { return { v.x, v.y, v.z, v.w }; }
		nlohmann::json quatJson(const glm::quat &q) { return { q.x, q.y, q.z, q.w }; }

		// Entity-id reference helpers: file-local id <-> entt::entity, valid
		// on both sides since idToEntity/idByEntity are fully populated
		// before any component load()/save() runs.
		entt::entity entityFromId(const ComponentLoadContext &context, int id) {
			if (id < 0)
				return entt::null;
			const auto found = context.idToEntity.find(id);
			return found == context.idToEntity.end() ? entt::null : found->second;
		}

		int idFromEntity(const ComponentSaveContext &context, entt::entity entity) {
			if (entity == entt::null)
				return -1;
			const auto found = context.idByEntity.find(entity);
			return found == context.idByEntity.end() ? -1 : found->second;
		}

		void registerName(ComponentRegistry &registry) {
			registry.registerCodec("Name",
				{
					.load = [](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
						context.registry.emplace<Common::Components::Name>(target, json.value("value", std::string()));
					},
					.save = [](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
						const auto *name = context.registry.try_get<Common::Components::Name>(source);
						if (!name)
							return false;
						json["value"] = name->name;
						return true;
					},
				});
		}

		void registerMeshResource(ComponentRegistry &registry) {
			registry.registerCodec("MeshResource",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							Meshes::Components::MeshResource mesh;
							const auto vertexByteOffset = json.value("vertexByteOffset", size_t{ 0 });
							const auto vertexByteLength = json.value("vertexByteLength", size_t{ 0 });
							const auto indexByteOffset = json.value("indexByteOffset", size_t{ 0 });
							const auto indexByteLength = json.value("indexByteLength", size_t{ 0 });
							mesh.vertices.resize(vertexByteLength / sizeof(Meshes::Vertex));
							std::memcpy(mesh.vertices.data(), context.meshBlob.data() + vertexByteOffset, vertexByteLength);
							mesh.indices.resize(indexByteLength / sizeof(Meshes::VertexIndex));
							std::memcpy(mesh.indices.data(), context.meshBlob.data() + indexByteOffset, indexByteLength);
							mesh.hasTangent = json.value("hasTangent", false);
							mesh.hasBitTangent = json.value("hasBitTangent", false);
							// Optional LOD chain (assets exported before LODs
							// existed simply have none - single implicit LOD).
							for (const auto &lodJson : json.value("lods", nlohmann::json::array()))
								mesh.lods.push_back({ lodJson.value("firstIndex", 0u), lodJson.value("indexCount", 0u),
									lodJson.value("error", 0.0f) });

							context.registry.emplace<Meshes::Components::MeshResource>(target, std::move(mesh));
							context.registry.emplace<BoundingVolumes::Components::AxisAlignedBoundingBox>(target,
								BoundingVolumes::Components::AxisAlignedBoundingBox::fromMinMax(
									glm::vec4(readVec3(json["aabbMin"]), 1.0f), glm::vec4(readVec3(json["aabbMax"]), 1.0f)));
							context.registry.emplace<Common::Components::ReferenceCount>(target);
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *mesh = context.registry.try_get<Meshes::Components::MeshResource>(source);
							if (!mesh)
								return false;
							const auto *aabb = context.registry.try_get<BoundingVolumes::Components::AxisAlignedBoundingBox>(source);

							const auto vertexByteOffset =
								context.appendMeshBytes(mesh->vertices.data(), mesh->vertices.size() * sizeof(Meshes::Vertex));
							const auto indexByteOffset =
								context.appendMeshBytes(mesh->indices.data(), mesh->indices.size() * sizeof(Meshes::VertexIndex));

							json["vertexByteOffset"] = vertexByteOffset;
							json["vertexByteLength"] = mesh->vertices.size() * sizeof(Meshes::Vertex);
							json["indexByteOffset"] = indexByteOffset;
							json["indexByteLength"] = mesh->indices.size() * sizeof(Meshes::VertexIndex);
							json["hasTangent"] = mesh->hasTangent;
							json["hasBitTangent"] = mesh->hasBitTangent;
							if (!mesh->lods.empty()) {
								nlohmann::json lodsJson = nlohmann::json::array();
								for (const auto &lod : mesh->lods) {
									nlohmann::json lodJson;
									lodJson["firstIndex"] = lod.firstIndex;
									lodJson["indexCount"] = lod.indexCount;
									lodJson["error"] = lod.error;
									lodsJson.push_back(std::move(lodJson));
								}
								json["lods"] = std::move(lodsJson);
							}
							if (aabb) {
								json["aabbMin"] = vec3Json(glm::vec3(aabb->center - aabb->extent));
								json["aabbMax"] = vec3Json(glm::vec3(aabb->center + aabb->extent));
							} else {
								json["aabbMin"] = vec3Json(glm::vec3(0.0f));
								json["aabbMax"] = vec3Json(glm::vec3(0.0f));
							}
							return true;
						},
				});
		}

		void registerMaterialReference(ComponentRegistry &registry) {
			registry.registerCodec("MaterialReference",
				{
					.load = [](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
						context.registry.emplace<Materials::Components::MaterialReference>(
							target, entityFromId(context, json.value("material", -1)));
					},
					.save = [](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
						const auto *reference = context.registry.try_get<Materials::Components::MaterialReference>(source);
						if (!reference)
							return false;
						json["material"] = idFromEntity(context, reference->materialEntity);
						return true;
					},
				});
		}

		void registerMaterial(ComponentRegistry &registry) {
			registry.registerCodec("Material",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							Materials::Components::Material material{
								.baseColor = readVec4(json["baseColor"]),
								.ambientColor = readVec4(json["ambientColor"]),
								.diffuseColor = readVec4(json["diffuseColor"]),
								.specularColor = readVec4(json["specularColor"]),
								.baseColorTexture = entityFromId(context, json.value("baseColorTexture", -1)),
								.ambientColorTexture = entityFromId(context, json.value("ambientColorTexture", -1)),
								.diffuseColorTexture = entityFromId(context, json.value("diffuseColorTexture", -1)),
								.specularColorTexture = entityFromId(context, json.value("specularColorTexture", -1)),
								.normalMap = entityFromId(context, json.value("normalMap", -1)),
								.metallicRoughnessTexture = entityFromId(context, json.value("metallicRoughnessTexture", -1)),
								.metallicTexture = entityFromId(context, json.value("metallicTexture", -1)),
								.roughnessTexture = entityFromId(context, json.value("roughnessTexture", -1)),
								.proceduralPattern = json.value("proceduralPattern", 0),
								.patternScale = json.value("patternScale", 1.0f),
								.hasTransparency = json.value("hasTransparency", false),
								.uvOffset = { json.value("uvOffsetX", 0.0f), json.value("uvOffsetY", 0.0f) },
								.uvScale = { json.value("uvScaleX", 1.0f), json.value("uvScaleY", 1.0f) },
								.uvRotation = json.value("uvRotation", 0.0f),
								.uvWrap = json.value("uvWrap", 0),
								.ambientOcclusionTexture = entityFromId(context, json.value("ambientOcclusionTexture", -1)),
								.displacementTexture = entityFromId(context, json.value("displacementTexture", -1)),
								.displacementScale = json.value("displacementScale", 0.015f),
							};
							context.registry.emplace<Materials::Components::Material>(target, material);
							context.registry.emplace<Common::Components::ReferenceCount>(target);
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *material = context.registry.try_get<Materials::Components::Material>(source);
							if (!material)
								return false;
							json["baseColor"] = vec4Json(material->baseColor);
							json["ambientColor"] = vec4Json(material->ambientColor);
							json["diffuseColor"] = vec4Json(material->diffuseColor);
							json["specularColor"] = vec4Json(material->specularColor);
							json["baseColorTexture"] = idFromEntity(context, material->baseColorTexture);
							json["ambientColorTexture"] = idFromEntity(context, material->ambientColorTexture);
							json["diffuseColorTexture"] = idFromEntity(context, material->diffuseColorTexture);
							json["specularColorTexture"] = idFromEntity(context, material->specularColorTexture);
							json["normalMap"] = idFromEntity(context, material->normalMap);
							json["metallicRoughnessTexture"] = idFromEntity(context, material->metallicRoughnessTexture);
							json["metallicTexture"] = idFromEntity(context, material->metallicTexture);
							json["roughnessTexture"] = idFromEntity(context, material->roughnessTexture);
							json["proceduralPattern"] = material->proceduralPattern;
							json["patternScale"] = material->patternScale;
							json["hasTransparency"] = material->hasTransparency;
							json["uvOffsetX"] = material->uvOffset.x;
							json["uvOffsetY"] = material->uvOffset.y;
							json["uvScaleX"] = material->uvScale.x;
							json["uvScaleY"] = material->uvScale.y;
							json["uvRotation"] = material->uvRotation;
							json["uvWrap"] = material->uvWrap;
							json["ambientOcclusionTexture"] = idFromEntity(context, material->ambientOcclusionTexture);
							json["displacementTexture"] = idFromEntity(context, material->displacementTexture);
							json["displacementScale"] = material->displacementScale;
							return true;
						},
				});
		}

		void registerTexture(ComponentRegistry &registry) {
			registry.registerCodec("Texture",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							const auto path = context.assetDirectory / json.value("path", std::string());
							const auto name = context.registry.all_of<Common::Components::Name>(target)
								? context.registry.get<Common::Components::Name>(target).name
								: path.stem().string();
							auto image = Textures::ImageInfo::fromFile(
								name, path.string(), static_cast<Textures::TextureType>(json.value("textureType", 0)));
							context.registry.emplace<Textures::ImageInfo>(target, std::move(image));
							context.registry.emplace<Common::Components::ReferenceCount>(target);
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *image = context.registry.try_get<Textures::ImageInfo>(source);
							if (!image)
								return false;

							// Filename derived from the texture's own Name
							// (sanitized) plus its file-local id - the id
							// alone already guarantees uniqueness, the name
							// is just for readability when browsing the
							// directory.
							std::string base = context.registry.all_of<Common::Components::Name>(source)
								? context.registry.get<Common::Components::Name>(source).name
								: std::string();
							for (auto &c : base)
								if (!std::isalnum(static_cast<unsigned char>(c)))
									c = '_';
							const auto fileName =
								(base.empty() ? std::string("texture") : base) + "_" + std::to_string(idFromEntity(context, source)) + ".png";
							const auto fullPath = context.assetDirectory / NativeAssetTexturesDirectory / fileName;
							std::filesystem::create_directories(fullPath.parent_path());
							// image->pixels is always 4 bytes/pixel (RGBA) - both
							// ImageInfo::fromFile and ::fromMemory force stb to
							// decode with desired_channels=4 regardless of the
							// source file's native format. image->depth instead
							// holds whatever channel count *stb detected in the
							// source file* (channels_in_file), which is often 3
							// for an RGB-only PNG (common for roughness/metalness
							// maps) - using it here as stbi_write_png's comp/
							// stride mismatched the real 4-byte layout, shearing
							// each row by a growing offset and corrupting the
							// exported PNG into interference-pattern noise.
							constexpr int channels = 4;
							stbi_write_png(fullPath.string().c_str(),
								static_cast<int>(image->width),
								static_cast<int>(image->height),
								channels,
								image->pixels.data(),
								static_cast<int>(image->width * channels));

							json["path"] =
								(std::filesystem::path(NativeAssetTexturesDirectory) / fileName).generic_string();
							json["textureType"] = static_cast<int>(image->type);
							return true;
						},
				});
		}

		void registerBone(ComponentRegistry &registry) {
			registry.registerCodec("Bone",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							Components::BoneBindPose bindPose{
								.parentBoneEntity = entityFromId(context, json.value("parentEntity", -1)),
								.position = readVec3(json["position"]),
								.rotation = readQuatXYZW(json["rotationXYZW"]),
								.scale = readVec3(json["scale"]),
							};
							context.registry.emplace<Components::BoneBindPose>(target, bindPose);
							context.registry.emplace<Animations::Components::Bone>(target, std::vector<entt::entity>{});
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *bindPose = context.registry.try_get<Components::BoneBindPose>(source);
							if (!bindPose)
								return false;
							json["parentEntity"] = idFromEntity(context, bindPose->parentBoneEntity);
							json["position"] = vec3Json(bindPose->position);
							json["rotationXYZW"] = quatJson(bindPose->rotation);
							json["scale"] = vec3Json(bindPose->scale);
							return true;
						},
				});
		}

		void registerBoneMesh(ComponentRegistry &registry) {
			registry.registerCodec("BoneMesh",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							const auto boneEntity = entityFromId(context, json.value("boneEntity", -1));
							const auto skinnedMeshEntity = entityFromId(context, json.value("skinnedMeshEntity", -1));
							if (boneEntity == entt::null || skinnedMeshEntity == entt::null)
								return;

							const auto offsetPosition = readVec3(json["offsetPosition"]);
							const auto offsetRotation = readQuatXYZW(json["offsetRotationXYZW"]);
							const auto offsetScale = readVec3(json["offsetScale"]);
							Spatials::Components::Spatial<Spatials::Components::Relative> offset{
								.position = glm::vec4(offsetPosition, 1.0f),
								.rotation = offsetRotation,
								.scale = glm::vec4(offsetScale, 0.0f),
								.model = composeModel(offsetPosition, offsetRotation, offsetScale),
							};

							std::vector<Animations::Components::VertexWeight> vertexWeights;
							for (const auto &vertexWeightJson : json.value("vertexWeights", nlohmann::json::array()))
								vertexWeights.push_back(
									{ vertexWeightJson.value("vertexIndex", 0u), vertexWeightJson.value("weight", 0.0f) });

							context.registry.emplace<Animations::Components::BoneMesh>(target,
								Animations::Components::BoneMesh{
									.boneEntity = boneEntity,
									.skinnedMeshEntity = skinnedMeshEntity,
									.offset = offset,
									.vertexWeights = std::move(vertexWeights),
								});
							// Requires boneEntity's own "Bone" component to
							// already be loaded - guaranteed as long as
							// AssetExporter writes bones before boneMeshes
							// (parent-first topological order, same
							// convention as v1's skeleton[]).
							context.registry.get<Animations::Components::Bone>(boneEntity).boneMeshEntities.push_back(target);
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *boneMesh = context.registry.try_get<Animations::Components::BoneMesh>(source);
							if (!boneMesh)
								return false;
							json["boneEntity"] = idFromEntity(context, boneMesh->boneEntity);
							json["skinnedMeshEntity"] = idFromEntity(context, boneMesh->skinnedMeshEntity);
							json["offsetPosition"] = vec3Json(glm::vec3(boneMesh->offset.position));
							json["offsetRotationXYZW"] = quatJson(boneMesh->offset.rotation);
							json["offsetScale"] = vec3Json(glm::vec3(boneMesh->offset.scale));

							nlohmann::json vertexWeightsJson = nlohmann::json::array();
							for (const auto &vertexWeight : boneMesh->vertexWeights) {
								nlohmann::json vertexWeightJson;
								vertexWeightJson["vertexIndex"] = vertexWeight.vertexIndex;
								vertexWeightJson["weight"] = vertexWeight.weight;
								vertexWeightsJson.push_back(std::move(vertexWeightJson));
							}
							json["vertexWeights"] = std::move(vertexWeightsJson);
							return true;
						},
				});
		}

		Components::IkSolverMode parseSolverMode(const std::string &value) {
			return value == "ccd" ? Components::IkSolverMode::Ccd : Components::IkSolverMode::Fabrik;
		}

		std::string solverModeToString(Components::IkSolverMode mode) {
			return mode == Components::IkSolverMode::Ccd ? "ccd" : "fabrik";
		}

		void registerExtremity(ComponentRegistry &registry) {
			registry.registerCodec("Extremity",
				{
					.load = [](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
						context.registry.emplace<Components::Extremity>(target,
							Components::Extremity{
								.chainLength = json.value("chainLength", 2),
								.role = json.value("role", std::string()),
								.solverMode = parseSolverMode(json.value("solverMode", std::string("fabrik"))),
							});
					},
					.save = [](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
						const auto *extremity = context.registry.try_get<Components::Extremity>(source);
						if (!extremity)
							return false;
						json["chainLength"] = extremity->chainLength;
						json["role"] = extremity->role;
						json["solverMode"] = solverModeToString(extremity->solverMode);
						return true;
					},
				});
		}

		void registerAttachmentPoint(ComponentRegistry &registry) {
			registry.registerCodec("AttachmentPoint",
				{
					.load = [](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
						context.registry.emplace<Components::AttachmentPoint>(
							target, Components::AttachmentPoint{ .boneEntity = entityFromId(context, json.value("boneEntity", -1)) });
					},
					.save = [](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
						const auto *attachmentPoint = context.registry.try_get<Components::AttachmentPoint>(source);
						if (!attachmentPoint)
							return false;
						json["boneEntity"] = idFromEntity(context, attachmentPoint->boneEntity);
						return true;
					},
				});
		}

		void registerTentacleSet(ComponentRegistry &registry) {
			registry.registerCodec("TentacleSet",
				{
					.load =
						[](entt::entity target, const nlohmann::json &json, ComponentLoadContext &context) {
							Components::TentacleSet tentacleSet;
							for (const auto &memberIdJson : json.value("memberEntities", nlohmann::json::array()))
								tentacleSet.memberEntities.push_back(entityFromId(context, memberIdJson.get<int>()));
							context.registry.emplace<Components::TentacleSet>(target, std::move(tentacleSet));
						},
					.save =
						[](entt::entity source, nlohmann::json &json, ComponentSaveContext &context) {
							const auto *tentacleSet = context.registry.try_get<Components::TentacleSet>(source);
							if (!tentacleSet)
								return false;
							nlohmann::json memberEntities = nlohmann::json::array();
							for (auto memberEntity : tentacleSet->memberEntities)
								memberEntities.push_back(idFromEntity(context, memberEntity));
							json["memberEntities"] = std::move(memberEntities);
							return true;
						},
				});
		}
	}  // namespace

	const ComponentRegistry &registry() {
		static const ComponentRegistry instance = [] {
			ComponentRegistry registry;
			registerName(registry);
			registerMeshResource(registry);
			registerMaterialReference(registry);
			registerMaterial(registry);
			registerTexture(registry);
			registerBone(registry);
			registerBoneMesh(registry);
			registerExtremity(registry);
			registerAttachmentPoint(registry);
			registerTentacleSet(registry);
			return registry;
		}();
		return instance;
	}
}  // namespace drk::Assets::BuiltinCodecs
