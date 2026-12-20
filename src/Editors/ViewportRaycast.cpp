#include "ViewportRaycast.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../Cameras/Components/Camera.hpp"
#include "../Nodes/Components/Node.hpp"
#include "../Nodes/Components/NodeMesh.hpp"

namespace drk::Editors {

	ViewportRay ViewportRaycast::buildCameraRay(entt::registry &registry,
		entt::entity cameraEntity,
		float localX,
		float localY,
		float width,
		float height) {
		const auto &camera = registry.get<Cameras::Components::Camera>(cameraEntity);
		auto perspective = camera.perspective;
		perspective[1][1] *= -1.0f;  // matches Root::renderGizmoGui's convention

		const float ndcX = (localX / width) * 2.0f - 1.0f;
		const float ndcY = 1.0f - (localY / height) * 2.0f;

		const auto inverseViewProjection = glm::inverse(perspective * camera.view);
		const auto nearPointH = inverseViewProjection * glm::vec4(ndcX, ndcY, 0.0f, 1.0f);
		const auto farPointH = inverseViewProjection * glm::vec4(ndcX, ndcY, 1.0f, 1.0f);
		const glm::vec3 origin(glm::vec3(nearPointH) / nearPointH.w);
		const glm::vec3 direction(glm::normalize(glm::vec3(farPointH) / farPointH.w - origin));
		return { origin, direction };
	}

	std::optional<ViewportRaycastHit> ViewportRaycast::raycastMeshes(entt::registry &registry, const ViewportRay &ray) {
		const auto findRoot = [&](entt::entity entity) {
			for (;;) {
				const auto *node = registry.try_get<Nodes::Components::Node>(entity);
				if (!node || node->parent == entt::null)
					return entity;
				entity = node->parent;
			}
		};

		std::optional<ViewportRaycastHit> best;
		float bestDistance = std::numeric_limits<float>::max();

		registry.view<BoundingVolumes::Components::AxisAlignedBoundingBox, Nodes::Components::NodeMesh>().each(
			[&](entt::entity nodeMeshEntity, const BoundingVolumes::Components::AxisAlignedBoundingBox &boundingBox,
				const Nodes::Components::NodeMesh &nodeMesh) {
				const glm::vec3 minCorner = glm::vec3(boundingBox.absoluteCenter) - glm::vec3(boundingBox.absoluteExtent);
				const glm::vec3 maxCorner = glm::vec3(boundingBox.absoluteCenter) + glm::vec3(boundingBox.absoluteExtent);
				float tMin = 0.0f;
				float tMax = std::numeric_limits<float>::max();
				// Which axis' slab produced the entry point - its sign gives
				// the hit face's normal.
				int entryAxis = -1;
				float entrySign = 1.0f;
				for (int axis = 0; axis < 3; axis++) {
					if (std::abs(ray.direction[axis]) < 1e-8f) {
						if (ray.origin[axis] < minCorner[axis] || ray.origin[axis] > maxCorner[axis])
							return;
						continue;
					}
					float t1 = (minCorner[axis] - ray.origin[axis]) / ray.direction[axis];
					float t2 = (maxCorner[axis] - ray.origin[axis]) / ray.direction[axis];
					float sign = -1.0f;
					if (t1 > t2) {
						std::swap(t1, t2);
						sign = 1.0f;
					}
					if (t1 > tMin) {
						tMin = t1;
						entryAxis = axis;
						entrySign = sign;
					}
					tMax = std::min(tMax, t2);
					if (tMin > tMax)
						return;
				}
				if (tMin < bestDistance) {
					bestDistance = tMin;
					ViewportRaycastHit hit;
					hit.nodeMeshEntity = nodeMeshEntity;
					hit.rootEntity = findRoot(nodeMesh.nodeEntity);
					hit.distance = tMin;
					hit.position = ray.origin + ray.direction * tMin;
					glm::vec3 normal(0.0f);
					if (entryAxis >= 0)
						normal[entryAxis] = entrySign;
					else
						normal = -ray.direction;  // ray started inside the box
					hit.normal = normal;
					best = hit;
				}
			});
		return best;
	}
}  // namespace drk::Editors
