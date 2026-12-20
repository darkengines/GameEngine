
#pragma once

#include <cstdint>
#include <glm/glm.hpp>

#include "../../Stores/Models/StoreItemLocation.hpp"

namespace drk::Lights::Models {
	struct DirectionalLight {
		Stores::Models::StoreItemLocation lightStoreItemLocation;
		Stores::Models::StoreItemLocation spatialStoreItemLocation;
		Stores::Models::StoreItemLocation cascadeStoreItemLocations[4];
		glm::vec4 cascadeSplits;
		uint32_t cascadeCount;
		uint32_t padding0;
		uint32_t padding1;
		uint32_t padding2;
	};
}
