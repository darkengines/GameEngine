#pragma once
#include <glm/glm.hpp>

#include "../../Spatials/Components/Spatial.hpp"

namespace drk::Animations::Models {
	struct BoneMesh {
		Spatials::Components::Spatial <Spatials::Components::Relative> spatialOffset;
	};
}