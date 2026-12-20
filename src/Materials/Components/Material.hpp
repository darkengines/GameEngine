#pragma once

#include <cstdint>
#include <string>
#include <glm/glm.hpp>
#include <optional>
#include <entt/entt.hpp>

namespace drk::Materials::Components {
	struct Material {
		std::string source;

		glm::vec4 baseColor;
		glm::vec4 ambientColor;
		glm::vec4 diffuseColor;
		glm::vec4 specularColor;

		entt::entity baseColorTexture = entt::null;
		entt::entity ambientColorTexture = entt::null;
		entt::entity diffuseColorTexture = entt::null;
		entt::entity specularColorTexture = entt::null;
		entt::entity normalMap = entt::null;
		entt::entity metallicRoughnessTexture = entt::null;
		entt::entity metallicTexture = entt::null;
		entt::entity roughnessTexture = entt::null;

		// Analytic pattern rendered by the mesh shader: 0 none, 1 world-space
		// checker (aligned across the level), 2 object-space checker.
		int proceduralPattern = 0;
		float patternScale = 1.0f;

		bool hasTransparency;

		// UV transform applied to every texture lookup of this material -
		// authored by the editor's texture-alignment tool (drag to offset,
		// Alt-drag to rotate, scroll to zoom). Order: scale, then rotate,
		// then offset (see materialUv() in Material.glsl).
		glm::vec2 uvOffset{ 0.0f, 0.0f };
		glm::vec2 uvScale{ 1.0f, 1.0f };
		float uvRotation = 0.0f;  // radians
		// CSS-background-like: 0 repeat, 1 no-repeat (outside [0,1] falls back
		// to the untextured color factors), 2 mirrored repeat.
		int uvWrap = 0;

		// Scan-quality PBR maps: baked ambient occlusion (multiplies albedo -
		// this renderer has no indirect term for it to attenuate physically,
		// so it acts as contact shadowing) and a height map driving parallax
		// occlusion mapping in the mesh shader. displacementScale is the
		// apparent depth in UV-tile units - 0.015 reads as believable relief
		// at 1m-per-tile; 0.05 (the original default) exaggerated every
		// surface into deep grooves (user-reported).
		entt::entity ambientOcclusionTexture = entt::null;
		entt::entity displacementTexture = entt::null;
		float displacementScale = 0.015f;
	};
}
