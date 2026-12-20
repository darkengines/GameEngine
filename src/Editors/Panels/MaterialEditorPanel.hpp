#pragma once

#include <entt/entt.hpp>
#include <filesystem>
#include <string>
#include <vector>

#include "../../Engine/EngineState.hpp"
#include "../EditorState.hpp"
#include "../MaterialLibrary.hpp"
#include "../TextureAssetCache.hpp"

namespace drk::Editors::Panels {
	// "Material" panel: shows and edits the material of the selected object's
	// mesh part (EditorState::editedNodeMeshEntity - set by the viewport
	// picker or the part list here). Textures (albedo/normal/metalness/
	// roughness), color factors, UV transform (offset/scale/rotation/wrap)
	// and transparency are editable; the material library (assets/materials/)
	// can be applied to the part or extended with the current material.
	class MaterialEditorPanel {
		public:
			MaterialEditorPanel(entt::registry &registry,
				Engine::EngineState &engineState,
				EditorState &editorState,
				TextureAssetCache &textureCache,
				MaterialLibrary &materialLibrary);

			void render(entt::entity selectedEntity);

		private:
			entt::registry &registry;
			Engine::EngineState &engineState;
			EditorState &editorState;
			TextureAssetCache &textureCache;
			MaterialLibrary &materialLibrary;

			// Texture files available to the slot pickers, scanned from the
			// assets tree (materials' textures/, assets/textures/, decals/).
			std::vector<std::filesystem::path> textureFiles;
			bool textureFilesScanned = false;
			char textureFilter[128] = {};

			char saveName[128] = {};
			char saveCollection[128] = {};
			// Library search box - with the full ambientCG import the library
			// holds ~2000 entries, unusable as a flat list.
			char libraryFilter[128] = {};

			void scanTextureFiles();
			// One texture slot row: thumbnail button opening the shared
			// texture-picker popup; returns true if the slot changed.
			bool textureSlot(const char *label,
				entt::entity &slotEntity,
				Textures::TextureType slotType,
				entt::entity materialEntity);
			std::vector<entt::entity> collectParts(entt::entity rootEntity);
	};
}  // namespace drk::Editors::Panels
