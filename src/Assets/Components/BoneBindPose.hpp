#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

namespace drk::Assets::Components {
	// Definition-layer bone topology + bind pose - deliberately not
	// Nodes::Components::Node/Spatials::Components::Spatial: those are
	// live scene-graph components that per-frame systems
	// (BoneSpatialSystem, SpatialSystem) sweep over the whole registry, and
	// a cached, shared definition entity (loaded once, reused by every
	// pooled instance) must never be swept up in that - only the per-
	// instance bone entities AssetManager::instantiate() builds from this
	// get the real Node/Spatial components.
	struct BoneBindPose {
		entt::entity parentBoneEntity = entt::null;
		glm::vec3 position{ 0.0f };
		glm::quat rotation = glm::identity<glm::quat>();
		glm::vec3 scale{ 1.0f };
	};
}  // namespace drk::Assets::Components
