#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../EditorState.hpp"
#include "../TextureAssetCache.hpp"

namespace drk::Editors::Panels {
	// "Decals" panel: browses assets/decals/ (subdirectory = collection tag),
	// shows thumbnails, and arms the PlaceDecal tool - the actual placement
	// click is handled by Root's viewport code (raycast -> DecalFactory).
	class DecalsPanel {
		public:
			DecalsPanel(EditorState &editorState, TextureAssetCache &textureCache);
			void render();

		private:
			struct DecalEntry {
				std::string collection;  // empty = root of assets/decals/
				std::filesystem::path path;
			};

			EditorState &editorState;
			TextureAssetCache &textureCache;
			std::vector<DecalEntry> decals;
			bool scanned = false;
			// Search box + display cap: the full ambientCG decal set is 100+
			// images, and every shown entry costs a live thumbnail texture.
			char filter[128] = {};

			void scan();
	};
}  // namespace drk::Editors::Panels
