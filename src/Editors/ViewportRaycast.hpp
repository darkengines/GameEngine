#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <optional>

namespace drk::Editors {
	struct ViewportRay {
		glm::vec3 origin;
		glm::vec3 direction;
	};

	struct ViewportRaycastHit {
		// The NodeMesh instance entity whose bounds were hit (the per-part
		// draw entity - what material overrides attach to).
		entt::entity nodeMeshEntity = entt::null;
		// That part's root, resolved up the Node.parent chain - what the rest
		// of the editor treats as "the selected thing".
		entt::entity rootEntity = entt::null;
		float distance = 0.0f;
		glm::vec3 position{ 0.0f };
		// Face normal of the AABB slab the ray entered through - exact for
		// the box primitives levels are built from, approximate for arbitrary
		// meshes (good enough for decal orientation).
		glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
	};

	// Shared viewport ray math for every click-driven tool (entity picking,
	// decal placement, texture alignment) so they all agree on what is under
	// the cursor.
	class ViewportRaycast {
		public:
			// localX/localY in pixels inside the scene image, extent its size.
			static ViewportRay buildCameraRay(entt::registry &registry,
				entt::entity cameraEntity,
				float localX,
				float localY,
				float width,
				float height);

			// Closest NodeMesh whose world AABB the ray hits, resolved to its
			// root; nullopt when nothing is under the ray.
			static std::optional<ViewportRaycastHit> raycastMeshes(entt::registry &registry, const ViewportRay &ray);
	};
}  // namespace drk::Editors
