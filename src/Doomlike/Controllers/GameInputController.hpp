#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>

#include "../../Windows/Window.hpp"

namespace drk::Game::Controllers {
	// Per-frame input state sampled from GLFW. Gameplay systems consume this
	// struct and never touch GLFW (or ImGui) directly, so they stay reusable
	// in other hosts (e.g. play-in-editor).
	struct InputSnapshot {
		glm::vec2 moveAxis{ 0.0f };   // x: strafe right positive, y: forward positive
		glm::vec2 lookDelta{ 0.0f };  // raw cursor delta in pixels since last poll
		bool jumpPressed = false;     // edge-triggered
		bool dashPressed = false;     // edge-triggered
		bool firePressed = false;     // edge-triggered
		bool firing = false;          // level-triggered
		int weaponSelect = -1;        // 0-based weapon index, -1 = no change
		int debugSpawn = -1;          // F1/F2 test spawns: 0 walker, 1 centipede
		bool quit = false;
	};

	class GameInputController {
		public:
			explicit GameInputController(const Windows::Window &window);
			// Captures the cursor (disabled + raw motion when available).
			void initialize();
			InputSnapshot poll();

		protected:
			const Windows::Window &window;
			glm::dvec2 lastCursorPosition{ 0.0 };
			bool firstPoll = true;
			bool jumpWasDown = false;
			bool dashWasDown = false;
			bool fireWasDown = false;
			bool debugSpawnWasDown[2] = { false, false };
	};
}  // namespace drk::Game::Controllers
