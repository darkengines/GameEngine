#include "PhysicsSystem.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <Jolt/Physics/Collision/RayCast.h>

#include <algorithm>

#include "../ObjectLayerPairFilter.hpp"

#include "../../Common/Components/Dirty.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../Components/Body.hpp"

namespace drk::Physics::Systems {
	PhysicsSystem::PhysicsSystem(JPH::PhysicsSystem& joltPhysicsSystem,
		JPH::TempAllocatorImpl& tempAllocator,
		JPH::JobSystemThreadPool& jobSystemThreadPool)
		: joltPhysicsSystem(joltPhysicsSystem),
		  tempAllocator(tempAllocator),
		  jobSystemThreadPool(jobSystemThreadPool) {
	}
	void PhysicsSystem::addBodies(entt::registry& registry) {
		auto view = registry.view<Components::Body>(entt::exclude<JPH::BodyID>);

		for (auto entity : view) {
			auto& bodyComp = registry.get<Components::Body>(entity);

			JPH::Vec3 position = JPH::Vec3(0, 0, 0);
			JPH::Quat rotation = JPH::Quat::sIdentity();

			if (registry.all_of<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity)) {
				auto& spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity);
				position = JPH::Vec3(spatial.position.x, spatial.position.y, spatial.position.z);
				rotation = JPH::Quat(spatial.rotation.x, spatial.rotation.y, spatial.rotation.z, spatial.rotation.w);
			}

			JPH::BodyCreationSettings settings(bodyComp.shape, position, rotation, bodyComp.motionType, bodyComp.collisionLayer);

			if (bodyComp.motionType == JPH::EMotionType::Dynamic) {
				settings.mMassPropertiesOverride.mMass = bodyComp.mass;
			}
			settings.mRestitution = bodyComp.restitution;
			settings.mFriction = bodyComp.friction;
			settings.mMotionQuality = bodyComp.motionQuality;
			settings.mGravityFactor = bodyComp.gravityFactor;
			// Map the Jolt body back to its ECS entity (used by raycast hits).
			settings.mUserData = static_cast<uint64_t>(entity);
			auto& bodyInterface = joltPhysicsSystem.GetBodyInterface();
			JPH::Body* body = bodyInterface.CreateBody(settings);
			if (body) {
				JPH::BodyID bodyID = body->GetID();
				bodyInterface.AddBody(bodyID, JPH::EActivation::Activate);
				if (bodyComp.initialVelocity != glm::vec3(0.0f)) {
					bodyInterface.SetLinearVelocity(bodyID,
						JPH::Vec3(bodyComp.initialVelocity.x, bodyComp.initialVelocity.y, bodyComp.initialVelocity.z));
				}
				registry.emplace<JPH::BodyID>(entity, bodyID);
			}
		}
	}

	void PhysicsSystem::syncNodeToPhysics(entt::registry& registry) {
		// Push the ABSOLUTE transform: for scene-graph children (composite
		// prefabs) the relative spatial is parent-local and would teleport the
		// collider to local coordinates. Dirtiness still keys on the relative
		// flag, which makeDirty propagates down the hierarchy.
		auto view = registry.view<Spatials::Components::Spatial<Spatials::Components::Absolute>,
			JPH::BodyID,
			Components::Body,
			Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Relative>>>();

		auto& bodyInterface = joltPhysicsSystem.GetBodyInterface();
		for (auto entity : view) {
			const auto& bodyComp = view.get<Components::Body>(entity);
			if (bodyComp.motionType == JPH::EMotionType::Dynamic)
				continue;

			const auto& spatial = view.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity);
			const auto& bodyID = view.get<JPH::BodyID>(entity);

			JPH::Vec3 joltPosition(spatial.position.x, spatial.position.y, spatial.position.z);
			JPH::Quat joltRotation(spatial.rotation.x, spatial.rotation.y, spatial.rotation.z, spatial.rotation.w);
			bodyInterface.SetPositionAndRotation(bodyID, joltPosition, joltRotation, JPH::EActivation::DontActivate);
		}
	}

	int PhysicsSystem::stepPhysics(float deltaTime, const std::function<void(float)>& preStep) {
		// Clamp so a hitch or breakpoint cannot trigger a spiral of death.
		accumulator += std::min(deltaTime, 0.25f);
		int subSteps = 0;
		while (accumulator >= fixedDeltaTime && subSteps < maxSubSteps) {
			if (preStep)
				preStep(fixedDeltaTime);
			joltPhysicsSystem.Update(fixedDeltaTime, 1, &tempAllocator, &jobSystemThreadPool);
			accumulator -= fixedDeltaTime;
			subSteps++;
		}
		if (subSteps == maxSubSteps)
			accumulator = 0.0f;
		return subSteps;
	}

	std::optional<RaycastHit> PhysicsSystem::raycastStatic(glm::vec3 origin, glm::vec3 direction, float maxDistance) {
		JPH::RRayCast ray{ JPH::Vec3(origin.x, origin.y, origin.z),
			JPH::Vec3(direction.x, direction.y, direction.z) * maxDistance };
		JPH::RayCastResult result;
		JPH::SpecifiedObjectLayerFilter objectLayerFilter(Layers::NON_MOVING);
		if (!joltPhysicsSystem.GetNarrowPhaseQuery().CastRay(ray, result, {}, objectLayerFilter, {}))
			return std::nullopt;

		const auto hitPoint = ray.GetPointOnRay(result.mFraction);
		JPH::BodyLockRead lock(joltPhysicsSystem.GetBodyLockInterfaceNoLock(), result.mBodyID);
		if (!lock.Succeeded())
			return std::nullopt;
		const auto normal = lock.GetBody().GetWorldSpaceSurfaceNormal(result.mSubShapeID2, hitPoint);
		return RaycastHit{
			{ hitPoint.GetX(), hitPoint.GetY(), hitPoint.GetZ() },
			{ normal.GetX(), normal.GetY(), normal.GetZ() },
			result.mFraction * maxDistance,
		};
	}

	void PhysicsSystem::syncPhysicsToNode(entt::registry& registry) {
		auto view = registry.view<Spatials::Components::Spatial<Spatials::Components::Relative>, JPH::BodyID, Components::Body>();

		auto& bodyInterface = joltPhysicsSystem.GetBodyInterface();
		for (auto entity : view) {
			const auto& bodyComp = view.get<Components::Body>(entity);
			if (bodyComp.motionType != JPH::EMotionType::Dynamic)
				continue;

			auto& spatial = view.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
			const auto& bodyID = view.get<JPH::BodyID>(entity);

			if (!bodyInterface.IsActive(bodyID))
				continue;

			JPH::Vec3 joltPosition;
			JPH::Quat joltRotation;
			bodyInterface.GetPositionAndRotation(bodyID, joltPosition, joltRotation);

			spatial.position = glm::vec4(joltPosition.GetX(), joltPosition.GetY(), joltPosition.GetZ(), 1.0f);
			spatial.rotation = glm::quat(joltRotation.GetW(), joltRotation.GetX(), joltRotation.GetY(), joltRotation.GetZ());

			registry.emplace_or_replace<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Relative>>>(entity);
		}
	}
}  // namespace drk::Physics::Systems
