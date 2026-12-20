#pragma once

#include "../../Assets/ComponentCodec.hpp"

namespace drk::Game::Levels {
	// Registers "PrefabPlacement" (wraps Prefabs::PrefabFactory, replicating
	// LevelSerializer::load/save's exact logic - identity branching,
	// primitive-vs-composite size reconstruction, light recycle/park) and
	// "ModelReference" (wraps Assets::AssetManager::instantiate(), the
	// genuinely new capability - non-prefab, imported-model scene content).
	// Both codecs require ComponentLoadContext::sceneContext/
	// ComponentSaveContext::sceneContext to point at a SceneLoadContext (see
	// SceneLoadContext.hpp) - never used outside SceneSerializer.
	namespace SceneCodecs {
		const Assets::ComponentRegistry &registry();
	}
}  // namespace drk::Game::Levels
