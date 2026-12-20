#pragma once

#include <entt/entt.hpp>
#include <vector>

namespace drk::Assets::Components {
	// One per AssetManager::instantiate() call whose model has baked
	// animation clips - every Animations::Components::Animation entity
	// created for this instance, so the editor's Animations panel can go
	// from a selected root entity to its list of clips without a
	// registry-wide view mixing every instance together. Mirrors
	// ExtremityCollection's role for per-instance bone tagging.
	struct AnimationInstance {
		std::vector<entt::entity> animationEntities;
	};
}  // namespace drk::Assets::Components
