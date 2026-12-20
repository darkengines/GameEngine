#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>

#include "../Systems/EnemySystem.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Walker AI: slow, tanky, walks straight at the player. Its own bespoke
	// wall-slide/terrain-following (different step/hover constants than
	// Rusher/Shooter's shared EnemySystem::applyGroundedMovement, and it
	// also needs to face its movement direction, which those two don't) plus
	// facing rotation for its loaded skinned-mesh model.
	class WalkerBehaviorSystem : public IBehaviorSystem {
		public:
			WalkerBehaviorSystem(entt::registry &registry, Systems::EnemySystem &enemySystem, Systems::PlayerSystem &playerSystem)
				: registry(registry), enemySystem(enemySystem), playerSystem(playerSystem) {}

			void fixedUpdate(float deltaTime) override;
			int priority() const override { return 10; }

		protected:
			entt::registry &registry;
			Systems::EnemySystem &enemySystem;
			Systems::PlayerSystem &playerSystem;
	};
}  // namespace drk::Game::Behaviors
