#pragma once

namespace drk::Game::Components {
	// Tag on pooled light-prefab roots between uses. Light GPU store slots are
	// iterated linearly by the shaders and never freed, so a cleared light
	// entity must stay alive: it is parked (zero color, far below the level)
	// and recycled by the next PointLight placement or level load.
	struct ParkedLight {};
}  // namespace drk::Game::Components
