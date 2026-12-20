#pragma once

#include <entt/entt.hpp>
#include <filesystem>

#include "../Prefabs/PrefabFactory.hpp"
#include "LevelSerializer.hpp"

namespace drk::Assets {
	class AssetManager;
}
namespace drk::Editors {
	class DecalFactory;
}

namespace drk::Game::Levels {
	// Second, additive persistence format alongside LevelSerializer's flat
	// levels/*.json - see SceneManifestFormat.hpp/SceneCodecs.hpp. Reuses the
	// exact generic entity+component manifest shape drk::Assets' native asset
	// format uses, so a scene can hold both prefab placements
	// ("PrefabPlacement", behaviorally identical to LevelSerializer's own
	// format) and non-prefab AssetManager-instantiated model references
	// ("ModelReference") - content LevelSerializer cannot represent.
	// LevelSerializer itself is untouched; this is a parallel mechanism, not
	// a replacement.
	class SceneSerializer {
		public:
			// sceneDirectory e.g. "scenes/arena1" - writes
			// scenes/arena1/arena1.json.
			static bool save(entt::registry &registry, const std::filesystem::path &sceneDirectory);

			// gameMode: PlayerSpawn/EnemySpawner/PointLight are returned as
			// data instead of being instantiated, matching
			// LevelSerializer::load's own gameMode semantics exactly (see
			// SceneCodecs.cpp's "PrefabPlacement" codec).
			// decalFactory rebuilds "Decal" entries; nullptr skips them.
			static LoadedLevel load(entt::registry &registry,
				Prefabs::PrefabFactory &prefabFactory,
				Assets::AssetManager &assetManager,
				const std::filesystem::path &sceneDirectory,
				bool gameMode,
				drk::Editors::DecalFactory *decalFactory = nullptr);

			// Removes every placed prefab (delegates to
			// LevelSerializer::clear, unchanged), every scene-placed model
			// instance (via AssetManager::destroyInstance), and every placed
			// decal.
			static void clear(entt::registry &registry, Assets::AssetManager &assetManager);
	};
}  // namespace drk::Game::Levels
