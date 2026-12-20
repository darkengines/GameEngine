#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>
#include <string>

namespace drk::Game::Components {
	// Tag on the root entity of every placed prefab; the sole component the
	// level serializer persists (composites are rebuilt from type + size).
	// `type` is a PrefabRegistry key (see Prefabs/PrefabRegistry.hpp), not a
	// closed enum: any code that registers a descriptor can introduce a new
	// kind without touching this component or PrefabFactory's dispatch.
	struct PrefabInstance {
		std::string type = "Wall";
		glm::vec3 size{ 1.0f };
	};
}  // namespace drk::Game::Components
