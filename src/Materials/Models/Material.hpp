#pragma once

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

namespace drk::Materials::Models {
	struct Material {
		glm::vec4 baseColor;
		glm::vec4 ambientColor;
		glm::vec4 diffuseColor;
		glm::vec4 specularColor;

		uint32_t hasBaseColorTexture;
		uint32_t hasAmbientColorTexture;
		uint32_t hasDiffuseColorTexture;
		uint32_t hasSpecularColorTexture;
		uint32_t hasNormalMap;
		uint32_t hasMetallicRoughnessMap;
		uint32_t hasMetallicMap;
		uint32_t hasRoughnessMap;

		uint32_t baseColorTextureIndex;
		uint32_t ambientColorTextureIndex;
		uint32_t diffuseColorTextureIndex;
		uint32_t specularColorTextureIndex;
		uint32_t normalMapIndex;
		uint32_t metallicRoughnessTextureIndex;
		uint32_t metallicTextureIndex;
		uint32_t roughnessTextureIndex;

		// Analytic pattern: 0 none, 1 world-space checker (aligned across the
		// level), 2 object-space checker (rotates with the object, seamless).
		uint32_t proceduralPattern;
		float patternScale;
		uint32_t padding0;
		uint32_t padding1;

		// UV transform (see Components::Material) - must mirror the std430
		// layout of Material.glsl exactly: vec2 needs 8-byte alignment, and
		// the struct's total size stays a multiple of 16 (vec4 alignment) so
		// the GPU-side array stride matches sizeof(Material).
		glm::vec2 uvOffset;
		glm::vec2 uvScale;
		float uvRotation;
		uint32_t uvWrap;
		uint32_t padding2;
		uint32_t padding3;

		// Scan-quality PBR maps (see Components::Material) - appended as a
		// full 16-byte-aligned block (uints + one float), keeping the struct
		// size a multiple of 16 (208 bytes).
		uint32_t hasAmbientOcclusionMap;
		uint32_t hasDisplacementMap;
		uint32_t ambientOcclusionMapIndex;
		uint32_t displacementMapIndex;
		float displacementScale;
		uint32_t padding4;
		uint32_t padding5;
		uint32_t padding6;
	};
}
