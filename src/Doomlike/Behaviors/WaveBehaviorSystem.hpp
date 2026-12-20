#pragma once

#include "../Systems/WaveSystem.hpp"
#include "../../Game/Behaviors/IBehaviorSystem.hpp"

namespace drk::Game::Behaviors {
	// Wraps the already self-contained WaveSystem behind IBehaviorSystem.
	// Disabled by Game.cpp when the runner game mode is active (waves don't
	// run there) - see IBehaviorSystem::setEnabled().
	class WaveBehaviorSystem : public IBehaviorSystem {
		public:
			explicit WaveBehaviorSystem(Systems::WaveSystem &waveSystem) : waveSystem(waveSystem) {}

			void fixedUpdate(float deltaTime) override { waveSystem.update(deltaTime); }
			int priority() const override { return 20; }

		protected:
			Systems::WaveSystem &waveSystem;
	};
}  // namespace drk::Game::Behaviors
