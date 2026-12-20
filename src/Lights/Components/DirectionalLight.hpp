
#pragma once

#include <array>
#include <cstdint>
#include <entt/entt.hpp>
#include <glm/glm.hpp>

namespace drk::Lights::Components {
	// Sun-style light. Shadows use cascaded shadow maps: cascadeCount ortho
	// perspectives refitted to slices of the camera frustum every frame.
	struct DirectionalLight {
		static constexpr uint32_t cascadeCount = 4;
		glm::vec3 direction{ -0.35f, -1.0f, -0.25f };
		// Farthest shadowed distance from the camera. Split positions blend
		// linear and logarithmic schemes by splitLambda (the practical scheme).
		float shadowRange = 96.0f;
		float splitLambda = 0.75f;
		// LightPerspective entities backing each cascade, created lazily by
		// DirectionalLightSystem (they carry no Spatial on purpose: their
		// matrices are ortho fits, not spatial-derived perspectives).
		std::array<entt::entity, cascadeCount> cascades{ entt::null, entt::null, entt::null, entt::null };
		// Far view-space depth of each cascade, written by the fitting pass.
		glm::vec4 splitDepths{ 0.0f };
		// The point this light aims itself at - see
		// DirectionalLightSystem::applyDirectionalAim. entt::null (the
		// default) means "no target, direction is whatever it was set to
		// directly" - only createDirectionalLight's own target wires this.
		entt::entity targetEntity = entt::null;
	};
}
