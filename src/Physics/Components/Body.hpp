#pragma once
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/Body.h>
#include <Jolt/Physics/Body/MotionQuality.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/glm.hpp>

namespace drk::Physics::Components {
	struct Body {
		JPH::EMotionType motionType = JPH::EMotionType::Dynamic;
		JPH::ShapeRefC shape;
		float mass = 1.0f;
		uint16_t collisionLayer = 0;
		// Applied once when the Jolt body is created (projectiles, throws).
		glm::vec3 initialVelocity{ 0.0f };
		// Jolt combines restitution with max(); its default of 0 means nothing
		// ever bounces unless a body opts in.
		float restitution = 0.0f;
		float friction = 0.5f;
		// LinearCast enables continuous collision for small fast bodies.
		JPH::EMotionQuality motionQuality = JPH::EMotionQuality::Discrete;
		// 0 = flies straight (sniper rounds), 1 = full gravity.
		float gravityFactor = 1.0f;
	};
}  // namespace drk::Physics::Components
