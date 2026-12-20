#pragma once

#include <entt/entt.hpp>
#include <filesystem>
#include <imgui.h>
#include <map>
#include <string>

#include "../Engine/EngineState.hpp"
#include "../Textures/TextureType.hpp"

namespace drk::Editors {
	// Session cache of texture entities keyed by (file path, texture type),
	// shared by every editor panel that needs textures: the same entity a
	// material slot references is the one previewed as an ImGui thumbnail.
	// Uploads are asynchronous by design: getTextureEntity() creates an
	// ImageInfo entity, TextureSystem::UploadTextures() (already in the frame
	// taskflow) uploads it next frame, and getThumbnail() returns null until
	// the Devices::Texture exists - callers just draw a placeholder meanwhile.
	class TextureAssetCache {
		public:
			TextureAssetCache(entt::registry &registry, Engine::EngineState &engineState);
			~TextureAssetCache();
			TextureAssetCache(const TextureAssetCache &) = delete;
			TextureAssetCache &operator=(const TextureAssetCache &) = delete;

			// The texture entity for this file (created on first call). Type
			// selects the upload format (sRGB for color, UNORM for data maps).
			entt::entity getTextureEntity(const std::filesystem::path &path, Textures::TextureType type);

			// ImGui texture id for the file (loads it as DiffuseColor if not
			// cached yet); nullptr while the upload is still pending.
			ImTextureID getThumbnail(const std::filesystem::path &path);

			// ImGui texture id for an already-existing texture entity (e.g. a
			// material's current albedo); nullptr while pending/invalid.
			ImTextureID getEntityThumbnail(entt::entity textureEntity);

		private:
			entt::registry &registry;
			Engine::EngineState &engineState;
			std::map<std::pair<std::string, Textures::TextureType>, entt::entity> entitiesByPathAndType;
			std::map<entt::entity, ImTextureID> descriptorsByEntity;
	};
}  // namespace drk::Editors
