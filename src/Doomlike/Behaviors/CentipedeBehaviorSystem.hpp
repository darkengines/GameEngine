#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>

#include "../Systems/EnemySystem.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Centipede AI: crawls any surface (floor, wall, ceiling) via a surface
	// frame (normal + heading) instead of grounded movement - the only
	// enemy type that climbs walls on purpose. Self-contained: unlike
	// Rusher/Shooter it does not share EnemySystem::applyGroundedMovement.
	class CentipedeBehaviorSystem : public IBehaviorSystem {
		public:
			CentipedeBehaviorSystem(entt::registry &registry, Systems::EnemySystem &enemySystem, Systems::PlayerSystem &playerSystem)
				: registry(registry), enemySystem(enemySystem), playerSystem(playerSystem) {}

			void fixedUpdate(float deltaTime) override;
			int priority() const override { return 10; }

		protected:
			entt::registry &registry;
			Systems::EnemySystem &enemySystem;
			Systems::PlayerSystem &playerSystem;
	};
}  // namespace drk::Game::Behaviors
