#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <vector>

namespace drk::Lights::Components {
	// Tags a light entity as having gizmo Line children built by
	// LightGizmoSystem - purely derived editor-runtime state (never
	// serialized, rebuilt fresh every session from the light's real data,
	// same as Assets::Components::AnimationInstance). builtOuterConeAngle/
	// builtDirection record what the current lines were built from, so
	// LightGizmoSystem::update() only rebuilds a spotlight/directional gizmo
	// when that value actually changes instead of every frame.
	struct LightGizmo {
		std::vector<entt::entity> lineEntities;
		float builtOuterConeAngle = 0.0f;
		glm::vec3 builtDirection{ 0.0f, 0.0f, 0.0f };
	};
}  // namespace drk::Lights::Components
