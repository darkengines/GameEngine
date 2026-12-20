#pragma once

#include <vector>

namespace drk::Game::Behaviors {
	// Uniform per-fixed-step update contract for gameplay actors (player,
	// enemies, waves, pickups...), mirroring the engine's proven
	// IStorageSystem/IDrawSystem multibinding pattern (see
	// Systems/IStorageSystem.hpp, Draws/Systems/IDrawSystem.hpp):
	// implementations register themselves as Fruit multibindings, the static
	// vector below is populated once - right after building the injector,
	// same spot as IStorageSystem::storageSystems - then sorted by
	// priority() and iterated every fixed physics substep. Adding a new
	// controllable actor never means editing a central call sequence by
	// hand, only registering one more implementation.
	class IBehaviorSystem {
		public:
			inline static std::vector<IBehaviorSystem *> behaviorSystems;

			virtual void fixedUpdate(float deltaTime) = 0;
			// Lower runs first; ties keep registration order
			// (std::stable_sort). Mirrors the game loop's previous implicit
			// call order (player, enemies, waves, pickups) as an explicit,
			// visible fact instead of "whatever DI produced".
			virtual int priority() const { return 0; }

			bool isEnabled() const { return enabled; }
			void setEnabled(bool value) { enabled = value; }

		protected:
			bool enabled = true;
	};
}  // namespace drk::Game::Behaviors
