#include "MaterialSystem.hpp"
#include "../../Common/Components/Name.hpp"
#include "../../Textures/Systems/TextureSystem.hpp"

namespace drk::Materials::Systems {

	MaterialSystem::MaterialSystem(
		const drk::Devices::DeviceContext& deviceContext,
		entt::registry& registry,
		Engine::EngineState& engineState
	) : StorageSystem(engineState, registry), deviceContext(deviceContext) {}

	void MaterialSystem::update(
		Models::Material& storedMaterial,
		const Materials::Components::Material& material
	) {
		storedMaterial.baseColor = material.baseColor;
		storedMaterial.ambientColor = material.ambientColor;
		storedMaterial.diffuseColor = material.diffuseColor;
		storedMaterial.specularColor = material.specularColor;
		storedMaterial.proceduralPattern = static_cast<uint32_t>(material.proceduralPattern);
		storedMaterial.patternScale = material.patternScale;
		storedMaterial.uvOffset = material.uvOffset;
		storedMaterial.uvScale = material.uvScale;
		storedMaterial.uvRotation = material.uvRotation;
		storedMaterial.uvWrap = static_cast<uint32_t>(material.uvWrap);
		storedMaterial.displacementScale = material.displacementScale;

		auto hasAmbientOcclusionMap = material.ambientOcclusionTexture != entt::null;
		auto hasDisplacementMap = material.displacementTexture != entt::null;
		storedMaterial.hasAmbientOcclusionMap = hasAmbientOcclusionMap;
		storedMaterial.hasDisplacementMap = hasDisplacementMap;
		if (hasAmbientOcclusionMap) {
			storedMaterial.ambientOcclusionMapIndex = registry.get<Devices::Texture>(material.ambientOcclusionTexture).index;
		}
		if (hasDisplacementMap) {
			storedMaterial.displacementMapIndex = registry.get<Devices::Texture>(material.displacementTexture).index;
		}

		auto hasBaseColorTexture = material.baseColorTexture != entt::null;
		auto hasAmbientColorTexture = material.ambientColorTexture != entt::null;
		auto hasDiffuseColorTexture = material.diffuseColorTexture != entt::null;
		auto hasSpecularColorTexture = material.specularColorTexture != entt::null;
		auto hasNormalMap = material.normalMap != entt::null;
		auto hasMetallicRoughnessMap = material.metallicRoughnessTexture != entt::null;
		auto hasMetallicMap = material.metallicTexture != entt::null;
		auto hasRoughnessMap = material.roughnessTexture != entt::null;

		storedMaterial.hasBaseColorTexture = hasBaseColorTexture;
		storedMaterial.hasAmbientColorTexture = hasAmbientColorTexture;
		storedMaterial.hasDiffuseColorTexture = hasDiffuseColorTexture;
		storedMaterial.hasSpecularColorTexture = hasSpecularColorTexture;
		storedMaterial.hasNormalMap = hasNormalMap;
		storedMaterial.hasMetallicRoughnessMap = hasMetallicRoughnessMap;
		storedMaterial.hasMetallicMap = hasMetallicMap;
		storedMaterial.hasRoughnessMap = hasRoughnessMap;

		if (hasBaseColorTexture) {
			storedMaterial.baseColorTextureIndex = registry.get<Devices::Texture>(
					material.baseColorTexture
				).index;
		}
		if (hasAmbientColorTexture) {
			storedMaterial.ambientColorTextureIndex = registry.get<Devices::Texture>(
					material.ambientColorTexture
				).index;
		}
		if (hasDiffuseColorTexture) {
			storedMaterial.diffuseColorTextureIndex = registry.get<Devices::Texture>(
					material.diffuseColorTexture
				).index;
		}
		if (hasSpecularColorTexture) {
			storedMaterial.specularColorTextureIndex = registry.get<Devices::Texture>(
					material.specularColorTexture
				).index;
		}
		if (hasNormalMap) {
			storedMaterial.normalMapIndex = registry.get<Devices::Texture>(
					material.normalMap
				).index;
		}
		if (hasMetallicRoughnessMap) {
			storedMaterial.metallicRoughnessTextureIndex = registry.get<Devices::Texture>(
					material.metallicRoughnessTexture
				).index;
		}
		if (hasMetallicMap) {
			storedMaterial.metallicTextureIndex = registry.get<Devices::Texture>(material.metallicTexture).index;
		}
		if (hasRoughnessMap) {
			storedMaterial.roughnessTextureIndex = registry.get<Devices::Texture>(material.roughnessTexture).index;
		}
	}

	entt::entity
	MaterialSystem::copyMaterialEntity(
		const entt::registry& source,
		entt::registry& destination,
		entt::entity sourceEntity
	) {
		const auto& material = source.get<Materials::Components::Material>(sourceEntity);

		auto newEntity = destination.create();
		Components::Material newMaterial{
			.source = material.source,
			.baseColor = material.baseColor,
			.ambientColor = material.ambientColor,
			.diffuseColor = material.diffuseColor,
			.specularColor = material.specularColor,

			.baseColorTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source,
				destination,
				material.baseColorTexture
			),
			.ambientColorTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source,
				destination,
				material.ambientColorTexture
			),
			.diffuseColorTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source,
				destination,
				material.diffuseColorTexture
			),
			.specularColorTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source,
				destination,
				material.specularColorTexture
			),
			.normalMap = Textures::Systems::TextureSystem::copyTextureEntity(source, destination, material.normalMap),
			.metallicRoughnessTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source,
				destination,
				material.metallicRoughnessTexture
			),
			.metallicTexture = Textures::Systems::TextureSystem::copyTextureEntity(source, destination, material.metallicTexture),
			.roughnessTexture = Textures::Systems::TextureSystem::copyTextureEntity(source, destination, material.roughnessTexture),

			.hasTransparency = material.hasTransparency,
			.uvOffset = material.uvOffset,
			.uvScale = material.uvScale,
			.uvRotation = material.uvRotation,
			.uvWrap = material.uvWrap,
			.ambientOcclusionTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source, destination, material.ambientOcclusionTexture),
			.displacementTexture = Textures::Systems::TextureSystem::copyTextureEntity(
				source, destination, material.displacementTexture),
			.displacementScale = material.displacementScale
		};
		auto name = source.get<Common::Components::Name>(sourceEntity);
		destination.emplace<Common::Components::Name>(newEntity, name);
		destination.emplace<Materials::Components::Material>(
			newEntity,
			newMaterial
		);

		return newEntity;
	}
}