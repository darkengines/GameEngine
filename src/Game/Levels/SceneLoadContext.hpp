#pragma once

#include "../Prefabs/PrefabFactory.hpp"
#include "LevelSerializer.hpp"

namespace drk::Assets {
	class AssetManager;
}
namespace drk::Editors {
	class DecalFactory;
}

namespace drk::Game::Levels {
	// What Assets::ComponentLoadContext::sceneContext points at while loading
	// a scene manifest - static_cast out of the opaque void* by SceneCodecs'
	// "PrefabPlacement"/"ModelReference" codecs only (see ComponentCodec.hpp's
	// sceneContext doc comment for why it has to be an opaque extension point
	// rather than a typed member: Assets/ must not depend on Game:: types).
	struct SceneLoadContext {
		Prefabs::PrefabFactory &prefabFactory;
		Assets::AssetManager &assetManager;
		// gameMode: PlayerSpawn/EnemySpawner/PointLight are returned as data
		// on `result` instead of being instantiated - same semantics as
		// LevelSerializer::load's own gameMode parameter.
		bool gameMode;
		LoadedLevel &result;
		// Rebuilds "Decal" entries on load; nullptr skips them (a caller
		// without decal support still loads everything else).
		drk::Editors::DecalFactory *decalFactory = nullptr;
		// The root the last "PrefabPlacement"/"ModelReference" codec created
		// for the file-entity currently being loaded - how a follow-up codec
		// on the same manifest entity ("MaterialOverride") finds the tree it
		// applies to. entt::null when the placement was skipped (gameMode
		// markers) or failed.
		entt::entity lastCreatedRoot = entt::null;
	};
}  // namespace drk::Game::Levels
