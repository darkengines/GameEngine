#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <imgui.h>
// imgui.h must come first.
#include <imfilebrowser.h>

#include <entt/entt.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../Assets/AssetManager.hpp"
#include "../../Editors/DecalFactory.hpp"
#include "../../Engine/EngineState.hpp"
#include "../Prefabs/PrefabFactory.hpp"

namespace drk::Game::Editors {
	// Editor panel for scene authoring: places references to assets/<name>/
	// models (via Assets::AssetManager, tagged Assets::Components::
	// ModelInstance) alongside PrefabPalette's own placed prefabs, then
	// saves/loads/clears both together as one scene directory via
	// Levels::SceneSerializer - see docs/LevelEditor.md. A sibling panel to
	// PrefabPalette, not a replacement: levels/*.json (PrefabPalette's
	// format) keeps working unchanged: a scene is the richer, additive
	// format for when non-prefab content is needed.
	//
	// Owns its own PrefabFactory/AssetManager (mirrors PrefabPalette owning
	// its own PrefabFactory) rather than sharing Root's/PrefabPalette's -
	// simplest option, avoids touching PrefabPalette's constructor, and the
	// GPU-data caches involved (mesh/material/texture) are keyed and
	// refcounted independently regardless of which PrefabFactory/
	// AssetManager instance touches them.
	class ScenePalette {
		public:
			ScenePalette(entt::registry &registry, Engine::EngineState &engineState);
			void render();
			// Re-lists assets/* on the next frame - poked by the Assets panel
			// after an import writes a new asset directory.
			void invalidateAssetList() { assetDirectoriesScanned = false; }
			// Shared with Root's decal-placement viewport tool, so placed and
			// scene-loaded decals go through one texture cache.
			drk::Editors::DecalFactory &getDecalFactory() { return decalFactory; }
			// Places a model 8m in front of the camera using the scale last
			// typed for that directory this session; on first placement the
			// scale is derived from the asset's own bounds so the model
			// arrives ~2m tall instead of raw-unit-sized (an FBX in
			// centimeters placed at scale 1 is a 180m giant with the camera
			// inside it - "I clicked and saw nothing"). The Assets gallery's
			// click-to-place goes through here so both panels share the
			// AssetManager cache and scale memory.
			void placeWithRememberedScale(const std::string &assetDirectory);

		protected:
			entt::registry &registry;
			Engine::EngineState &engineState;
			Prefabs::PrefabFactory prefabFactory;
			Assets::AssetManager assetManager;
			drk::Editors::DecalFactory decalFactory;
			ImGui::FileBrowser saveDialog;
			ImGui::FileBrowser loadDialog;
			// assets/* subdirectories containing a <name>.json manifest,
			// rescanned each time the panel opens the picker (cheap, and
			// picks up assets exported since the editor started).
			std::vector<std::string> assetDirectories;
			bool assetDirectoriesScanned = false;
			// Persists the editable placement scale per asset directory
			// across frames (mirrors PrefabPalette's nextSizeByButtonKey) -
			// there is no "natural" scale recorded in the asset format
			// itself (see EnemySystem::walkerModelScale for how a specific
			// gameplay call site picks one), so the editor just remembers
			// whatever the user last typed for that asset this session.
			std::unordered_map<std::string, glm::vec3> nextScaleByAssetDirectory;
			// Separate from nextScaleByAssetDirectory on purpose: that map
			// gets a 1.0 placeholder inserted for every scanned directory the
			// instant the Scenes panel draws its per-frame list (so its drag
			// field has something to show) - looking there for "has this been
			// resolved yet" would always find an entry already present and
			// skip auto-detection entirely. This one is only ever written by
			// placeWithRememberedScale.
			std::unordered_map<std::string, glm::vec3> autoScaleByAssetDirectory;

			void scanAssetDirectories();
			void place(const std::string &assetDirectory, glm::vec3 scale);
			glm::vec3 computeInitialScale(const std::string &assetDirectory);
	};
}  // namespace drk::Game::Editors
