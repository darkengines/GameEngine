#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>

#include "../Systems/EnemySystem.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Rusher AI: homes straight at the player and damages on contact. Uses
	// EnemySystem::applyGroundedMovement for the shared wall-slide/terrain/
	// obstacle mechanics (shared with Shooter) and advances the shared
	// animation clock (its own bobbing hover is the only thing that reads
	// it) once per substep, before any other enemy behavior runs.
	class RusherBehaviorSystem : public IBehaviorSystem {
		public:
			RusherBehaviorSystem(entt::registry &registry, Systems::EnemySystem &enemySystem, Systems::PlayerSystem &playerSystem)
				: registry(registry), enemySystem(enemySystem), playerSystem(playerSystem) {}

			void fixedUpdate(float deltaTime) override;
			int priority() const override { return 10; }

		protected:
			entt::registry &registry;
			Systems::EnemySystem &enemySystem;
			Systems::PlayerSystem &playerSystem;
	};
}  // namespace drk::Game::Behaviors
