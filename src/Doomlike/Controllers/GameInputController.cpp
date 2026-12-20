#include "GameInputController.hpp"

#include <GLFW/glfw3.h>

namespace drk::Game::Controllers {
	GameInputController::GameInputController(const Windows::Window &window) : window(window) {}

	void GameInputController::initialize() {
		auto glfwWindow = window.GetWindow();
		glfwSetInputMode(glfwWindow, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
		if (glfwRawMouseMotionSupported())
			glfwSetInputMode(glfwWindow, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
		// Presses shorter than one poll interval still register as PRESS once.
		glfwSetInputMode(glfwWindow, GLFW_STICKY_KEYS, GLFW_TRUE);
		glfwSetInputMode(glfwWindow, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
	}

	InputSnapshot GameInputController::poll() {
		auto glfwWindow = window.GetWindow();
		InputSnapshot snapshot;

		auto isDown = [&](int key) { return glfwGetKey(glfwWindow, key) == GLFW_PRESS; };

		// Poll both AZERTY and QWERTY bindings.
		if (isDown(GLFW_KEY_W) || isDown(GLFW_KEY_Z))
			snapshot.moveAxis.y += 1.0f;
		if (isDown(GLFW_KEY_S))
			snapshot.moveAxis.y -= 1.0f;
		if (isDown(GLFW_KEY_D))
			snapshot.moveAxis.x += 1.0f;
		if (isDown(GLFW_KEY_A) || isDown(GLFW_KEY_Q))
			snapshot.moveAxis.x -= 1.0f;

		const auto jumpDown = isDown(GLFW_KEY_SPACE);
		snapshot.jumpPressed = jumpDown && !jumpWasDown;
		jumpWasDown = jumpDown;

		const auto dashDown = isDown(GLFW_KEY_LEFT_SHIFT);
		snapshot.dashPressed = dashDown && !dashWasDown;
		dashWasDown = dashDown;

		for (int weaponIndex = 0; weaponIndex < 6; weaponIndex++) {
			if (isDown(GLFW_KEY_1 + weaponIndex))
				snapshot.weaponSelect = weaponIndex;
		}

		for (int spawnIndex = 0; spawnIndex < 2; spawnIndex++) {
			const auto down = isDown(GLFW_KEY_F1 + spawnIndex);
			if (down && !debugSpawnWasDown[spawnIndex])
				snapshot.debugSpawn = spawnIndex;
			debugSpawnWasDown[spawnIndex] = down;
		}

		const auto fireDown = glfwGetMouseButton(glfwWindow, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
		snapshot.firing = fireDown;
		snapshot.firePressed = fireDown && !fireWasDown;
		fireWasDown = fireDown;
		snapshot.quit = isDown(GLFW_KEY_ESCAPE);

		glm::dvec2 cursorPosition;
		glfwGetCursorPos(glfwWindow, &cursorPosition.x, &cursorPosition.y);
		if (!firstPoll)
			snapshot.lookDelta = glm::vec2(cursorPosition - lastCursorPosition);
		lastCursorPosition = cursorPosition;
		firstPoll = false;

		return snapshot;
	}
}  // namespace drk::Game::Controllers
