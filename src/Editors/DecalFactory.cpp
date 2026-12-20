#define GLM_ENABLE_EXPERIMENTAL
#include "DecalFactory.hpp"

#include <glm/gtx/quaternion.hpp>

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
#include "../Spatials/Systems/SpatialSystem.hpp"
#include "../Textures/ImageInfo.hpp"
#include "Components/Decal.hpp"

namespace drk::Editors {
	namespace {
		// Unit quad in the XY plane facing +Z, UV 0..1 (v down), full white
		// vertex color - the decal texture supplies all the color/alpha.
		Meshes::Components::MeshResource buildQuadMesh() {
			Meshes::Components::MeshResource mesh;
			const glm::vec4 normal{ 0.0f, 0.0f, 1.0f, 0.0f };
			const glm::vec4 tangent{ 1.0f, 0.0f, 0.0f, 0.0f };
			const glm::vec4 bitangent{ 0.0f, 1.0f, 0.0f, 0.0f };
			const std::array<glm::vec2, 4> corners{ { { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f }, { -0.5f, 0.5f } } };
			for (const auto &corner : corners) {
				Meshes::Vertex vertex{};
				vertex.position = glm::vec4(corner.x, corner.y, 0.0f, 1.0f);
				vertex.normal = normal;
				vertex.tangent = tangent;
				vertex.bitangent = bitangent;
				vertex.diffuseColor = glm::vec4(1.0f);
				vertex.textureCoordinates = glm::vec4(corner.x + 0.5f, 0.5f - corner.y, 0.0f, 0.0f);
				mesh.vertices.push_back(vertex);
			}
			mesh.indices = { 0, 1, 2, 2, 3, 0 };
			mesh.hasTangent = true;
			mesh.hasBitTangent = true;
			return mesh;
		}
	}  // namespace

	entt::entity DecalFactory::getTextureEntity(const std::filesystem::path &texturePath) {
		const auto key = texturePath.generic_string();
		if (const auto found = textureEntitiesByPath.find(key);
			found != textureEntitiesByPath.end() && registry.valid(found->second))
			return found->second;
		auto image = Textures::ImageInfo::fromFile(
			texturePath.stem().string(), texturePath.string(), Textures::TextureType::DiffuseColor);
		if (image.pixels.empty() || image.width == 0)
			return entt::null;
		auto entity = registry.create();
		registry.emplace<Common::Components::Name>(entity, texturePath.stem().string());
		registry.emplace<Textures::ImageInfo>(entity, std::move(image));
		registry.emplace<Common::Components::ReferenceCount>(entity);
		textureEntitiesByPath[key] = entity;
		return entity;
	}

	entt::entity DecalFactory::place(const std::filesystem::path &texturePath,
		glm::vec3 position,
		glm::vec3 normal,
		glm::vec2 size,
		float rotationAroundNormal) {
		// Quad faces +Z; orient +Z along the surface normal, then spin
		// around it. glm::rotation() degenerates for antiparallel vectors -
		// handle the straight-down case explicitly.
		normal = glm::normalize(normal);
		glm::quat align;
		if (glm::dot(normal, glm::vec3(0.0f, 0.0f, -1.0f)) > 0.9999f)
			align = glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
		else
			align = glm::rotation(glm::vec3(0.0f, 0.0f, 1.0f), normal);
		const auto rotation = glm::angleAxis(rotationAroundNormal, normal) * align;
		// 4 mm off the surface: invisible as an offset, decisive against
		// z-fighting.
		return placeWithTransform(texturePath, position + normal * 0.004f, rotation, size);
	}

	entt::entity DecalFactory::placeWithTransform(const std::filesystem::path &texturePath,
		glm::vec3 position,
		glm::quat rotation,
		glm::vec2 size) {
		const auto textureEntity = getTextureEntity(texturePath);
		if (textureEntity == entt::null)
			return entt::null;

		auto meshEntity = registry.create();
		registry.emplace<Common::Components::Name>(meshEntity, std::string("DecalQuad"));
		registry.emplace<Meshes::Components::MeshResource>(meshEntity, buildQuadMesh());
		registry.emplace<Common::Components::ReferenceCount>(meshEntity);

		auto materialEntity = registry.create();
		Materials::Components::Material material{
			.baseColor = glm::vec4(1.0f),
			.ambientColor = glm::vec4(0.4f, 0.4f, 0.4f, 1.0f),
			.diffuseColor = glm::vec4(1.0f),
			.specularColor = glm::vec4(0.05f, 0.05f, 0.05f, 1.0f),
			.diffuseColorTexture = textureEntity,
			.hasTransparency = true,
		};
		registry.emplace<Materials::Components::Material>(materialEntity, material);
		registry.emplace<Common::Components::Name>(materialEntity, texturePath.stem().string() + " decal");
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Materials::Components::MaterialReference>(meshEntity, materialEntity);

		auto nodeEntity = registry.create();
		registry.emplace<Nodes::Components::Node>(nodeEntity, Nodes::Components::Node{});
		registry.emplace<Common::Components::Name>(nodeEntity, "Decal " + texturePath.stem().string());
		registry.emplace<Components::Decal>(nodeEntity, Components::Decal{ texturePath.generic_string(), size });

		auto nodeMeshEntity = registry.create();
		registry.emplace<Nodes::Components::NodeMesh>(
			nodeMeshEntity, Nodes::Components::NodeMesh{ .nodeEntity = nodeEntity, .meshEntity = meshEntity });
		registry.emplace<Meshes::Components::Mesh>(nodeMeshEntity, true, true);
		registry.emplace<BoundingVolumes::Components::AxisAlignedBoundingBox>(nodeMeshEntity,
			BoundingVolumes::Components::AxisAlignedBoundingBox::fromMinMax(
				{ -0.5f, -0.5f, -0.02f, 1.0f }, { 0.5f, 0.5f, 0.02f, 1.0f }));

		Nodes::Components::NodeMeshCollection collection;
		collection.nodeMeshes.push_back(nodeMeshEntity);
		registry.emplace<Nodes::Components::NodeMeshCollection>(nodeEntity, std::move(collection));

		const auto scale = glm::vec4(size.x, size.y, 1.0f, 0.0f);
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Relative>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = scale });
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Absolute>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = scale });
		Spatials::Systems::SpatialSystem::makeDirty(registry, nodeEntity);
		return nodeEntity;
	}

	void DecalFactory::destroy(entt::registry &registry, entt::entity decalRootEntity) {
		if (decalRootEntity == entt::null || !registry.valid(decalRootEntity))
			return;
		if (const auto *collection = registry.try_get<Nodes::Components::NodeMeshCollection>(decalRootEntity)) {
			// Copy first: destroying NodeMesh entities mutates the registry.
			// The quad mesh + material entities are NOT destroyed here on
			// purpose: the engine-wide on_destroy<NodeMesh> release hooks
			// (PrefabFactory/AssetManager) already decrement the mesh's
			// ReferenceCount (1 for a decal) and destroy mesh + material at
			// zero - destroying them again here would double-destroy.
			const auto nodeMeshes = collection->nodeMeshes;
			for (const auto nodeMeshEntity : nodeMeshes)
				if (registry.valid(nodeMeshEntity))
					registry.destroy(nodeMeshEntity);
		}
		registry.destroy(decalRootEntity);
	}
}  // namespace drk::Editors
