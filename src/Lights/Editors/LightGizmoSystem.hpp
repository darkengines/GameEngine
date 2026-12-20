#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <vector>

namespace drk::Lights::Editors {
	// Editor-only: builds and maintains schematic 3D arrow gizmos for
	// point/spot/directional lights, so a light is visible/identifiable at a
	// glance without selecting it first. Built on top of the Lines module
	// (src/Lines/) - each gizmo is a handful of persistent Line entities
	// parented under the light, so they inherit its position (and, for
	// spot/directional, its orientation) through the normal scene-graph
	// propagation instead of any bespoke transform logic. Owned directly by
	// Root (like PrefabPalette/ScenePalette) - never constructed by
	// drkgame, which has no use for editor gizmos.
	class LightGizmoSystem {
		public:
			explicit LightGizmoSystem(entt::registry &registry);

			// Reconciles every point/spot/directional light's gizmo: builds
			// one for lights that don't have one yet, rebuilds a
			// spotlight/directional light's lines when its driving
			// parameter (cone angle / direction) has changed since they
			// were last built. Call once per frame.
			void update();

		private:
			entt::registry &registry;
			entt::entity materialEntity;

			void buildPointLightGizmo(entt::entity lightEntity);
			void buildSpotlightGizmo(entt::entity lightEntity, float outerConeAngle);
			void buildDirectionalLightGizmo(entt::entity lightEntity, const glm::vec3 &direction);
			// A spotlight's or directional light's target entity - small
			// static "asterisk" marker, built once (a target has no
			// parameter to react to).
			void buildTargetGizmo(entt::entity targetEntity);

			// One straight Line entity from start to end, in the parent's
			// local space.
			entt::entity addLineSegment(entt::entity parentEntity, glm::vec3 start, glm::vec3 end);
			// A shaft plus two back-angled barb segments at the tip -
			// appends every created Line entity to lineEntities.
			void addArrow(std::vector<entt::entity> &lineEntities, entt::entity parentEntity, glm::vec3 start, glm::vec3 end);

			// entt::on_destroy<LightGizmo> hook: a light's gizmo Line
			// entities are ordinary children, not otherwise reachable once
			// the LightGizmo component listing them is gone, so they need
			// explicit cleanup - mirrors AssetManager::releaseMeshReference's
			// on_destroy pattern.
			void onGizmoDestroyed(entt::registry &registry, entt::entity lightEntity);
	};
}  // namespace drk::Lights::Editors
