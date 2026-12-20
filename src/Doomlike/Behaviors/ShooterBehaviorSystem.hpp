#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>

#include "../Systems/EnemySystem.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Shooter AI: keeps a preferred range, strafes side to side, and fires
	// dodgeable projectiles. Uses EnemySystem::applyGroundedMovement for the
	// shared wall-slide/terrain/obstacle mechanics (shared with Rusher).
	class ShooterBehaviorSystem : public IBehaviorSystem {
		public:
			ShooterBehaviorSystem(entt::registry &registry, Systems::EnemySystem &enemySystem, Systems::PlayerSystem &playerSystem)
				: registry(registry), enemySystem(enemySystem), playerSystem(playerSystem) {}

			void fixedUpdate(float deltaTime) override;
			int priority() const override { return 10; }

		protected:
			entt::registry &registry;
			Systems::EnemySystem &enemySystem;
			Systems::PlayerSystem &playerSystem;
	};
}  // namespace drk::Game::Behaviors
