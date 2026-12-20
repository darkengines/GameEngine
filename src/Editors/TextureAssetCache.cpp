#include "TextureAssetCache.hpp"

#include <imgui_impl_vulkan.h>

#include "../Common/Components/Name.hpp"
#include "../Common/Components/ReferenceCount.hpp"
#include "../Devices/Texture.hpp"
#include "../Textures/ImageInfo.hpp"

namespace drk::Editors {

	TextureAssetCache::TextureAssetCache(entt::registry &registry, Engine::EngineState &engineState)
		: registry(registry), engineState(engineState) {}

	TextureAssetCache::~TextureAssetCache() {
		for (auto &[entity, descriptor] : descriptorsByEntity)
			ImGui_ImplVulkan_RemoveTexture((VkDescriptorSet)descriptor);
	}

	entt::entity TextureAssetCache::getTextureEntity(const std::filesystem::path &path, Textures::TextureType type) {
		const auto key = std::make_pair(path.generic_string(), type);
		const auto found = entitiesByPathAndType.find(key);
		if (found != entitiesByPathAndType.end() && registry.valid(found->second))
			return found->second;

		std::error_code errorCode;
		if (!std::filesystem::exists(path, errorCode))
			return entt::null;

		auto image = Textures::ImageInfo::fromFile(path.stem().string(), path.string(), type);
		if (image.pixels.empty() || image.width == 0 || image.height == 0)
			return entt::null;

		auto entity = registry.create();
		registry.emplace<Common::Components::Name>(entity, path.stem().string());
		registry.emplace<Textures::ImageInfo>(entity, std::move(image));
		registry.emplace<Common::Components::ReferenceCount>(entity);
		entitiesByPathAndType[key] = entity;
		return entity;
	}

	ImTextureID TextureAssetCache::getThumbnail(const std::filesystem::path &path) {
		return getEntityThumbnail(getTextureEntity(path, Textures::TextureType::DiffuseColor));
	}

	ImTextureID TextureAssetCache::getEntityThumbnail(entt::entity textureEntity) {
		if (textureEntity == entt::null || !registry.valid(textureEntity))
			return ImTextureID{};
		const auto found = descriptorsByEntity.find(textureEntity);
		if (found != descriptorsByEntity.end())
			return found->second;
		// Upload happens in the frame taskflow (TextureSystem::UploadTextures)
		// - until then there is no image view to wrap.
		const auto *texture = registry.try_get<Devices::Texture>(textureEntity);
		if (!texture)
			return ImTextureID{};
		const auto descriptor = (ImTextureID)(void *)ImGui_ImplVulkan_AddTexture(
			(VkSampler)engineState.GetDefaultTextureSampler(),
			(VkImageView)texture->imageView,
			static_cast<VkImageLayout>(vk::ImageLayout::eShaderReadOnlyOptimal));
		descriptorsByEntity[textureEntity] = descriptor;
		return descriptor;
	}
}  // namespace drk::Editors
