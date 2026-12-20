#pragma once

#include <glm/glm.hpp>
#include <string>

namespace drk::Editors::Components {
	// Tags a placed decal's root entity. Decals are textured, normal-aligned
	// quads rendered through the ordinary mesh pipeline (alpha-blended,
	// depth-sorted with the other transparent draws) - not screen-space
	// projected decals. texturePath is kept for scene serialization: a saved
	// scene stores path+transform and the quad is rebuilt on load.
	struct Decal {
		std::string texturePath;
		glm::vec2 size{ 0.5f, 0.5f };
	};
}  // namespace drk::Editors::Components
