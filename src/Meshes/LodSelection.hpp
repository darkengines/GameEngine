#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <utility>

#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../Nodes/Components/NodeMesh.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "Components/MeshResource.hpp"

namespace drk::Meshes {
	// Discrete LOD selection by screen coverage (bounding radius over camera
	// distance) - called per draw batch per frame from the pipelines'
	// getBufferInfo, so a level change needs no dirty tracking at all.
	// Returns {firstIndex within the mesh's index buffer, indexCount}.
	// Meshes without a LOD chain (prefab primitives, legacy assets) get their
	// full index range.
	inline std::pair<uint32_t, uint32_t> selectLodRange(
		const entt::registry &registry, entt::entity drawEntity, entt::entity cameraEntity) {
		const auto *nodeMesh = registry.try_get<Nodes::Components::NodeMesh>(drawEntity);
		if (!nodeMesh)
			return { 0u, 0u };
		const auto *meshResource = registry.try_get<Components::MeshResource>(nodeMesh->meshEntity);
		if (!meshResource)
			return { 0u, 0u };
		if (meshResource->lods.empty())
			return { 0u, static_cast<uint32_t>(meshResource->indices.size()) };
		if (meshResource->lods.size() == 1)
			return { meshResource->lods[0].firstIndex, meshResource->lods[0].indexCount };

		if (cameraEntity == entt::null || !registry.valid(cameraEntity))
			return { meshResource->lods[0].firstIndex, meshResource->lods[0].indexCount };
		const auto *cameraSpatial =
			registry.try_get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(cameraEntity);
		const auto *nodeSpatial =
			registry.try_get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(nodeMesh->nodeEntity);
		if (!cameraSpatial || !nodeSpatial)
			return { meshResource->lods[0].firstIndex, meshResource->lods[0].indexCount };

		// World-space bounding radius: the mesh AABB extent (definition
		// space) scaled by the instance, falling back to the instance scale
		// alone when no AABB was exported.
		float radius = 1.0f;
		if (const auto *aabb =
				registry.try_get<BoundingVolumes::Components::AxisAlignedBoundingBox>(nodeMesh->meshEntity))
			radius = glm::length(glm::vec3(aabb->extent));
		const glm::vec3 absoluteScale = glm::abs(glm::vec3(nodeSpatial->scale));
		radius *= glm::max(absoluteScale.x, glm::max(absoluteScale.y, absoluteScale.z));

		const float distance =
			glm::max(glm::distance(glm::vec3(cameraSpatial->position), glm::vec3(nodeSpatial->position)), 0.01f);
		const float coverage = radius / distance;

		// Switch points tuned for "full detail until it stops mattering":
		// below each threshold the next-coarser level takes over.
		constexpr float coverageThresholds[] = { 0.25f, 0.10f, 0.04f };
		size_t level = 0;
		for (const float threshold : coverageThresholds) {
			if (coverage >= threshold || level + 1 >= meshResource->lods.size())
				break;
			level++;
		}
		const auto &lod = meshResource->lods[level];
		return { lod.firstIndex, lod.indexCount };
	}
}  // namespace drk::Meshes
