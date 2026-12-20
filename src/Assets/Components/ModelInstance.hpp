#pragma once

#include <string>

namespace drk::Assets::Components {
	// Tag + provenance on the root entity AssetManager::instantiate() returns,
	// recorded only by *scene-placement* call sites (Game::Scenes::SceneCodecs'
	// "ModelReference" codec) - never by AssetManager::instantiate() itself,
	// since that call is also used for runtime-only spawns (e.g. EnemySystem's
	// pooled arachnotron walkers) that must never be picked up by a scene
	// save. Mirrors Game::Components::PrefabInstance's scoping role for
	// PrefabFactory-built roots, but for AssetManager-built ones.
	struct ModelInstance {
		std::string assetDirectory;  // as authored (e.g. "../../../assets/arachnotron") -
									  // same working-directory-relative convention
									  // AssetManager's existing callers already use,
									  // NOT relative to the scene manifest's directory.
		bool includeAnimations = true;
	};
}  // namespace drk::Assets::Components
