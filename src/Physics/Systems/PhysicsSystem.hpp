#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>

#include <entt/entt.hpp>
#include <functional>
#include <glm/glm.hpp>
#include <optional>

namespace drk::Physics::Systems {
	struct RaycastHit {
		glm::vec3 position;
		glm::vec3 normal;
		float distance;
	};

	class PhysicsSystem {
		protected:
			JPH::PhysicsSystem& joltPhysicsSystem;
			JPH::TempAllocatorImpl& tempAllocator;
			JPH::JobSystemThreadPool& jobSystemThreadPool;
			float accumulator = 0.0f;

		public:
			static constexpr float fixedDeltaTime = 1.0f / 60.0f;
			static constexpr int maxSubSteps = 5;

			PhysicsSystem(JPH::PhysicsSystem& joltPhysicsSystem,
				JPH::TempAllocatorImpl& tempAllocator,
				JPH::JobSystemThreadPool& jobSystemThreadPool);
			JPH::PhysicsSystem& getJoltPhysicsSystem() { return joltPhysicsSystem; }
			JPH::TempAllocatorImpl& getTempAllocator() { return tempAllocator; }
			void addBodies(entt::registry& registry);
			// Pushes ECS transforms to Jolt for static/kinematic bodies whose
			// spatial is dirty. Dynamic bodies are owned by the simulation and
			// are never written from the ECS side.
			void syncNodeToPhysics(entt::registry& registry);
			// Fixed-timestep accumulator; preStep runs before each substep with
			// the fixed delta (used by gameplay to drive characters). Returns the
			// number of substeps executed so callers can latch edge inputs.
			int stepPhysics(float deltaTime, const std::function<void(float)>& preStep = {});
			// Fraction [0,1) of a fixed step accumulated since the last substep;
			// renderers interpolate between the previous and current physics
			// states with it so motion does not advance in 1/60s jumps.
			float getInterpolationAlpha() const { return accumulator / fixedDeltaTime; }
			void syncPhysicsToNode(entt::registry& registry);
			// Ray query against static (NON_MOVING) geometry only; direction must
			// be normalized. Used by procedural animation for foot placement and
			// surface adhesion.
			std::optional<RaycastHit> raycastStatic(glm::vec3 origin, glm::vec3 direction, float maxDistance);
	};
}  // namespace drk::Physics::Systems
