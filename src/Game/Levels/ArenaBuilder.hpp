#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <vector>

#include "../Components/PrefabKeys.hpp"
#include "../Prefabs/PrefabFactory.hpp"

namespace drk::Game::Levels {
	// Hardcoded MVP arena: 40x40 floor, perimeter walls, a few pillars.
	// Replaced by JSON level loading in the authoring phase.
	// Returns obstacle discs (xz center, radius in .w) for enemy avoidance.
	inline std::vector<glm::vec4> buildArena(Prefabs::PrefabFactory &factory) {
		using Prefabs::PrefabDef;

		const auto identity = glm::identity<glm::quat>();

		factory.instantiate({ PrefabKeys::Floor, { 0.0f, -0.5f, 0.0f }, identity, { 40.0f, 1.0f, 40.0f } });

		factory.instantiate({ PrefabKeys::Wall, { 0.0f, 2.0f, -20.5f }, identity, { 42.0f, 5.0f, 1.0f } });
		factory.instantiate({ PrefabKeys::Wall, { 0.0f, 2.0f, 20.5f }, identity, { 42.0f, 5.0f, 1.0f } });
		factory.instantiate({ PrefabKeys::Wall, { -20.5f, 2.0f, 0.0f }, identity, { 1.0f, 5.0f, 42.0f } });
		factory.instantiate({ PrefabKeys::Wall, { 20.5f, 2.0f, 0.0f }, identity, { 1.0f, 5.0f, 42.0f } });

		factory.instantiate({ PrefabKeys::Pillar, { -10.0f, 2.0f, -10.0f }, identity, { 2.0f, 4.0f, 2.0f } });
		factory.instantiate({ PrefabKeys::Pillar, { 10.0f, 2.0f, -10.0f }, identity, { 2.0f, 4.0f, 2.0f } });
		factory.instantiate({ PrefabKeys::Pillar, { -10.0f, 2.0f, 10.0f }, identity, { 2.0f, 4.0f, 2.0f } });
		factory.instantiate({ PrefabKeys::Pillar, { 10.0f, 2.0f, 10.0f }, identity, { 2.0f, 4.0f, 2.0f } });
		factory.instantiate({ PrefabKeys::Pillar, { 0.0f, 1.0f, 0.0f }, identity, { 4.0f, 2.0f, 4.0f } });

		return {
			{ -10.0f, -10.0f, 0.0f, 1.5f },
			{ 10.0f, -10.0f, 0.0f, 1.5f },
			{ -10.0f, 10.0f, 0.0f, 1.5f },
			{ 10.0f, 10.0f, 0.0f, 1.5f },
			{ 0.0f, 0.0f, 0.0f, 2.9f },
		};
	}
}  // namespace drk::Game::Levels
