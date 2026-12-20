#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include "../Controllers/GameInputController.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Wraps PlayerSystem::fixedUpdate behind the uniform IBehaviorSystem
	// contract. Player input is the one behavior that needs more than dt:
	// the resolved per-substep InputSnapshot (edge-latching across rendered
	// frames stays in the input-timing code that produces it) is handed in
	// via setInput() once before the fixed-step behavior pass runs, so
	// fixedUpdate(float) itself stays uniform with every other behavior.
	class PlayerBehaviorSystem : public IBehaviorSystem {
		public:
			explicit PlayerBehaviorSystem(Systems::PlayerSystem &playerSystem) : playerSystem(playerSystem) {}

			void setInput(const Controllers::InputSnapshot &input) { pendingInput = input; }
			void fixedUpdate(float deltaTime) override { playerSystem.fixedUpdate(pendingInput, deltaTime); }
			int priority() const override { return 0; }

		protected:
			Systems::PlayerSystem &playerSystem;
			Controllers::InputSnapshot pendingInput;
	};
}  // namespace drk::Game::Behaviors
