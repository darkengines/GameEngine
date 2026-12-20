#pragma once

#include <string>
#include <vector>
#include "entt/entity/entity.hpp"
#include "../Vertex.hpp"
#include "../../Materials/Components/Material.hpp"

namespace drk::Meshes::Components {
	// One level of the (optional) LOD chain: an index range within `indices`.
	// LODs are non-destructive by construction - they are additional index
	// sets over the SAME, untouched vertex array (meshopt_simplify only
	// drops indices, never rewrites vertices), and lods[0] is always the
	// original full-resolution index set.
	struct MeshLod {
		uint32_t firstIndex = 0;
		uint32_t indexCount = 0;
		// meshopt simplification error (relative to mesh extents) - kept for
		// future screen-error-driven selection; 0 for the original level.
		float error = 0.0f;
	};

	struct MeshResource {
		std::vector<Vertex> vertices;
		// With a LOD chain: LOD0's original indices first, then each coarser
		// level appended - one GPU index buffer holds the whole chain and
		// levels select [firstIndex, firstIndex+indexCount). Without a chain
		// (prefab primitives, legacy assets): just the mesh's indices.
		std::vector<VertexIndex> indices;
		bool hasTangent;
		bool hasBitTangent;
		// Empty = single implicit LOD spanning all of `indices`.
		std::vector<MeshLod> lods;
	};
}