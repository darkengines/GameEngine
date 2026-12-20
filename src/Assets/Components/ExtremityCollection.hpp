#pragma once

#include <entt/entt.hpp>
#include <vector>

namespace drk::Assets::Components {
	// One per AssetManager::instantiate() call whose model has Extremitys -
	// the instance-side bone entities (not the shared definition ones) that
	// carry a copied Extremity tag, so a per-instance behavior (e.g. a
	// procedural leg IK system) can find "this pooled instance's feet"
	// without a registry-wide view mixing every pooled instance together.
	// Mirrors Nodes::Components::NodeMeshCollection's role for meshes.
	struct ExtremityCollection {
		std::vector<entt::entity> extremityBoneEntities;
	};
}  // namespace drk::Assets::Components
