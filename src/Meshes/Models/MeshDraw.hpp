#pragma once

#include "../../Common/ComponentIndex.hpp"
#include "../../Stores/Models/StoreItemLocation.hpp"

namespace drk::Meshes::Models {
	struct MeshDraw {
		alignas(8) Stores::Models::StoreItemLocation meshItemLocation;
		alignas(8) Stores::Models::StoreItemLocation objectItemLocation;
		alignas(8) Stores::Models::StoreItemLocation cameraItemLocation;
		// Per-draw material: usually the mesh's own material, but a
		// MaterialReference component on the NodeMesh instance entity
		// overrides it - one shared mesh can render with a different
		// material per placed object without duplicating mesh GPU data.
		alignas(8) Stores::Models::StoreItemLocation materialItemLocation;
	};
}