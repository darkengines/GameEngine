#pragma once

#include "../Systems/PickupSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Wraps the already self-contained PickupSystem behind IBehaviorSystem.
	class PickupBehaviorSystem : public IBehaviorSystem {
		public:
			explicit PickupBehaviorSystem(Systems::PickupSystem &pickupSystem) : pickupSystem(pickupSystem) {}

			void fixedUpdate(float deltaTime) override { pickupSystem.update(deltaTime); }
			int priority() const override { return 30; }

		protected:
			Systems::PickupSystem &pickupSystem;
	};
}  // namespace drk::Game::Behaviors
