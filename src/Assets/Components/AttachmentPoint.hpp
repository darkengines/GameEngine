#pragma once

#include <entt/entt.hpp>

namespace drk::Assets::Components {
	// A named socket (its Name is the socket's label, e.g. "weapon1" -
	// distinct from whatever the referenced bone happens to be called)
	// pointing at the bone instance a prop/weapon should be parented to.
	struct AttachmentPoint {
		entt::entity boneEntity = entt::null;
	};
}  // namespace drk::Assets::Components
