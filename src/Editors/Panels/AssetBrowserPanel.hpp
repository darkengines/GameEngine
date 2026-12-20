#pragma once

#include <imgui.h>
// imgui.h must come first.
#include <imfilebrowser.h>

#include <entt/entt.hpp>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "../../Loaders/AssimpLoader.hpp"
#include "../TextureAssetCache.hpp"

namespace drk::Editors::Panels {
	// "Assets" panel: browses the assets/ tree (models, materials, textures,
	// skyboxes, decals) with texture previews, and hosts the import tool -
	// pick any Assimp-supported source file (fbx/glb/gltf/obj/...), it is
	// converted once into the engine's native directory format
	// (AssetExporter), after which only the native asset is used; the Assimp
	// source plays no further role at runtime.
	class AssetBrowserPanel {
		public:
			AssetBrowserPanel(entt::registry &registry,
				const Loaders::AssimpLoader &assimpLoader,
				TextureAssetCache &textureCache,
				std::function<void()> onAssetsChanged,
				// Called with the asset directory (as listed) when a model
				// tile is clicked - places it into the scene.
				std::function<void(const std::string &)> onPlaceModel);

			void render();

		private:
			struct ModelEntry {
				std::string name;
				std::filesystem::path directory;
				// <directory>/preview.png - pre-rendered clay thumbnail
				// (generated at import); empty if absent.
				std::filesystem::path previewPath;
				int entityCount = 0;
				int meshCount = 0;
				int animationCount = 0;
				std::vector<std::filesystem::path> texturePaths;
			};

			entt::registry &registry;
			const Loaders::AssimpLoader &assimpLoader;
			TextureAssetCache &textureCache;
			std::function<void()> onAssetsChanged;
			std::function<void(const std::string &)> onPlaceModel;

			ImGui::FileBrowser importDialog;
			std::string importStatus;

			std::vector<ModelEntry> models;
			std::vector<std::filesystem::path> looseTextures;
			bool scanned = false;
			int selectedModel = -1;
			// Search box + gallery cap (each shown tile is a live texture) -
			// needed since the PolyHaven import brought hundreds of models.
			char filter[128] = {};

			void scan();
			void importSource(const std::filesystem::path &sourcePath);
	};
}  // namespace drk::Editors::Panels
