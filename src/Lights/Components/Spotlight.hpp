#pragma once
#include <entt/entity/entity.hpp>

namespace drk::Lights::Components {
	struct Spotlight {
		float innerConeAngle;
		float outerConeAngle;
		float constantAttenuation;
		float linearAttenuation;
		float quadraticAttenuation;
		// The (independent, unparented) point this spotlight aims itself at
		// - see SpotlightSystem::processDirtyItems, which recomputes
		// direction from position->targetEntity every frame. entt::null
		// here (the default for existing positional emplace<Spotlight>(...)
		// call sites) means "no target, doesn't aim at anything."
		entt::entity targetEntity = entt::null;
	};
}
