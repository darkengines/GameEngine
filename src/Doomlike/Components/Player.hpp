#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>

namespace drk::Game::Components {
	// Player movement tunables and state. Tuned for a fast, snappy,
	// quake-flavoured feel: high ground speed, strong acceleration,
	// meaningful air control and a burst dash.
	struct Player {
		// Tunables
		float groundSpeed = 14.0f;
		float groundAcceleration = 90.0f;
		float airAcceleration = 30.0f;
		float friction = 9.0f;
		float jumpSpeed = 9.0f;
		float gravity = 25.0f;
		float dashSpeed = 32.0f;
		float dashDuration = 0.15f;
		float dashCooldown = 0.8f;
		float eyeHeight = 1.6f;
		float mouseSensitivity = 0.0015f;

		// State
		float yaw = 0.0f;
		float pitch = 0.0f;
		glm::vec3 velocity{ 0.0f };
		float dashTimeLeft = 0.0f;
		float dashCooldownLeft = 0.0f;
		float fireCooldownLeft = 0.0f;
		int currentWeapon = 0;
		glm::vec3 dashDirection{ 0.0f };
		bool onGround = false;
	};
}  // namespace drk::Game::Components
