#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

#include "../Prefabs/PrefabFactory.hpp"

namespace drk::Editors {
	class MaterialLibrary;
	class DecalFactory;
}  // namespace drk::Editors

namespace drk::Game::Levels {
	// Gameplay data extracted while loading a level in game mode.
	struct PointLightSpec {
		glm::vec3 position;
		glm::vec4 color;
	};
	struct LoadedLevel {
		std::optional<glm::vec3> playerSpawn;
		std::vector<glm::vec3> enemySpawnPoints;
		std::vector<glm::vec4> obstacleDiscs;  // xz center + radius (pillars)
		std::vector<entt::entity> healthPickups;
		std::vector<PointLightSpec> pointLights;
	};

	// Persists levels as a flat JSON list of prefab instances (type, transform,
	// authored size). Loading rebuilds everything through the PrefabFactory -
	// composites regenerate their children - so the format stays tiny and
	// stable across visual/collider changes.
	//
	// Two additive, optional extensions (old level files load unchanged):
	// a per-entry "materialDirectory" (a MaterialLibrary directory, e.g.
	// "assets/materials/Bricks/Bricks090") applied as that prefab's first
	// mesh part's material override, and a top-level "decals" array (see
	// SceneCodecs.cpp's "Decal" codec for the exact shape) placed via
	// DecalFactory. Both need real gameplay-visible dressing (drkgame only
	// ever loads this flat format, never the Scenes directory format), so
	// they are resolved here rather than requiring the Scenes format.
	// materialLibrary/decalFactory are nullptr-able: passing neither keeps
	// exactly the old prefab-only behavior.
	class LevelSerializer {
		public:
			static bool save(entt::registry &registry, const std::string &path);
			// gameMode: spawn/enemy markers are returned as data instead of
			// being instantiated, and colliders are always created.
			static LoadedLevel load(entt::registry &registry,
				Prefabs::PrefabFactory &factory,
				const std::string &path,
				bool gameMode,
				drk::Editors::MaterialLibrary *materialLibrary = nullptr,
				drk::Editors::DecalFactory *decalFactory = nullptr);
			// Editor: removes every placed prefab (and composite children).
			static void clear(entt::registry &registry);
	};
}  // namespace drk::Game::Levels
