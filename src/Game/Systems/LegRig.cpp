#include "LegRig.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"

namespace drk::Game::Systems {
	namespace {
		// Analytic two-bone IK: returns the knee position for a hip->target
		// chain of lengths l1/l2, bending towards the pole direction.
		glm::vec3 solveKnee(glm::vec3 hip, glm::vec3 target, float l1, float l2, glm::vec3 pole) {
			auto toTarget = target - hip;
			float distance = glm::length(toTarget);
			distance = std::clamp(distance, 0.01f, l1 + l2 - 0.001f);
			const auto direction = glm::normalize(toTarget);

			// Law of cosines: distance from hip to the knee's projection on the
			// hip-target axis, then the perpendicular offset.
			const float along = (l1 * l1 - l2 * l2 + distance * distance) / (2.0f * distance);
			const float perpendicular = std::sqrt(std::max(l1 * l1 - along * along, 0.0f));

			auto side = pole - direction * glm::dot(pole, direction);
			const float sideLength = glm::length(side);
			if (sideLength < 0.001f) {
				// Degenerate pole: pick any perpendicular.
				side = glm::abs(direction.y) < 0.9f ? glm::cross(direction, glm::vec3(0, 1, 0))
													: glm::cross(direction, glm::vec3(1, 0, 0));
			} else {
				side /= sideLength;
			}
			return hip + direction * along + glm::normalize(side) * perpendicular;
		}

		void placeSegmentBetween(entt::registry &registry,
			entt::entity entity,
			glm::vec3 from,
			glm::vec3 to,
			float thickness,
			glm::vec3 up) {
			auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
			const auto delta = to - from;
			const float length = glm::length(delta);
			if (length < 0.001f)
				return;
			const auto direction = delta / length;
			auto reference = up;
			if (std::abs(glm::dot(reference, direction)) > 0.95f)
				reference = std::abs(direction.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
			spatial.position = glm::vec4((from + to) * 0.5f, 1.0f);
			spatial.rotation = glm::quatLookAt(direction, reference);
			spatial.scale = glm::vec4(thickness, thickness, length, 0.0f);
			Spatials::Systems::SpatialSystem::makeDirty(registry, entity);
		}
	}  // namespace

	RigLeg LegRig::createLeg(Prefabs::PrefabFactory &factory,
		entt::entity parentSegment,
		glm::vec3 hipOffset,
		glm::vec3 outDirection,
		int phaseGroup,
		glm::vec3 parkPosition,
		float thickness,
		glm::vec4 color) {
		RigLeg leg;
		leg.parentSegment = parentSegment;
		leg.hipOffset = hipOffset;
		leg.outDirection = outDirection;
		leg.phaseGroup = phaseGroup;
		leg.upperEntity = factory.createBoxVisual(parkPosition, glm::identity<glm::quat>(),
			glm::vec3(thickness), color);
		leg.lowerEntity = factory.createBoxVisual(parkPosition, glm::identity<glm::quat>(),
			glm::vec3(thickness), color);
		leg.footEntity = factory.createSphereVisual(parkPosition, glm::vec3(thickness * 1.1f), color);
		return leg;
	}

	glm::vec3 LegRig::idealFootPosition(entt::registry &registry,
		Physics::Systems::PhysicsSystem &physics,
		const RigLeg &leg,
		glm::vec3 surfaceNormal,
		glm::vec3 velocity) const {
		const auto &parentSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(leg.parentSegment);
		const glm::vec3 parentPosition(parentSpatial.position);
		const auto parentRotation = parentSpatial.rotation;

		auto anchor = parentPosition + parentRotation * (leg.hipOffset + leg.outDirection * outReach) +
			velocity * strideLead;
		// Project the anchor onto the walking surface. Reject hits far below
		// the body plane (past an edge the ray would plant the foot at the
		// bottom of the cliff and visually tear the leg apart).
		const float castStart = 0.6f;
		const auto hit = physics.raycastStatic(anchor + surfaceNormal * castStart, -surfaceNormal,
			castStart + lowerLength + 0.4f);
		if (hit.has_value())
			return hit->position;
		// No reachable surface: keep the foot near the body plane.
		return anchor - surfaceNormal * lowerLength * 0.7f;
	}

	bool LegRig::groupMayStep(int phaseGroup) const {
		for (const auto &leg : legs) {
			if (leg.phaseGroup != phaseGroup && leg.stepProgress < 1.0f)
				return false;
		}
		return true;
	}

	void LegRig::plantAll(entt::registry &registry, Physics::Systems::PhysicsSystem &physics) {
		for (auto &leg : legs) {
			const auto &parentSpatial =
				registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(leg.parentSegment);
			const auto surfaceNormal = parentSpatial.rotation * glm::vec3(0.0f, 1.0f, 0.0f);
			leg.footPosition = idealFootPosition(registry, physics, leg, surfaceNormal, glm::vec3(0.0f));
			leg.stepProgress = 1.0f;
		}
	}

	void LegRig::update(entt::registry &registry,
		Physics::Systems::PhysicsSystem &physics,
		glm::vec3 velocity,
		float deltaTime) {
		const float maxReach = upperLength + lowerLength;
		for (auto &leg : legs) {
			const auto &parentSpatial =
				registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(leg.parentSegment);
			const glm::vec3 parentPosition(parentSpatial.position);
			const auto parentRotation = parentSpatial.rotation;
			const auto hip = parentPosition + parentRotation * leg.hipOffset;
			// Each leg walks on its parent segment's own surface (the segment
			// up axis): a centipede straddling floor and wall keeps every leg
			// on its local surface.
			const auto surfaceNormal = parentRotation * glm::vec3(0.0f, 1.0f, 0.0f);

			if (leg.stepProgress < 1.0f) {
				leg.stepProgress = std::min(leg.stepProgress + deltaTime / stepDuration, 1.0f);
				const float arc = std::sin(leg.stepProgress * glm::pi<float>()) * stepArcHeight;
				leg.footPosition =
					glm::mix(leg.stepFrom, leg.stepTo, leg.stepProgress) + surfaceNormal * arc;
			} else {
				const auto ideal = idealFootPosition(registry, physics, leg, surfaceNormal, velocity);
				const float drift = glm::distance(leg.footPosition, ideal);
				const bool overstretched = glm::distance(hip, leg.footPosition) > maxReach * 0.98f;
				if ((drift > stepThreshold && groupMayStep(leg.phaseGroup)) || drift > maxReach || overstretched) {
					leg.stepFrom = leg.footPosition;
					leg.stepTo = ideal;
					leg.stepProgress = 0.0f;
				}
			}

			// Never draw a broken leg: clamp the foot to the reachable sphere.
			const auto hipToFoot = leg.footPosition - hip;
			const float footDistance = glm::length(hipToFoot);
			if (footDistance > maxReach)
				leg.footPosition = hip + hipToFoot * (maxReach / footDistance);

			const auto poleDirection = parentRotation * leg.outDirection + surfaceNormal * 0.6f;
			const auto knee = solveKnee(hip, leg.footPosition, upperLength, lowerLength, poleDirection);
			placeVisuals(registry, leg, hip, knee, surfaceNormal);
		}
	}

	void LegRig::placeVisuals(entt::registry &registry,
		const RigLeg &leg,
		glm::vec3 hip,
		glm::vec3 knee,
		glm::vec3 surfaceNormal) {
		constexpr float thickness = 0.07f;
		placeSegmentBetween(registry, leg.upperEntity, hip, knee, thickness, surfaceNormal);
		placeSegmentBetween(registry, leg.lowerEntity, knee, leg.footPosition, thickness, surfaceNormal);
		auto &footSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(leg.footEntity);
		footSpatial.position = glm::vec4(leg.footPosition, 1.0f);
		Spatials::Systems::SpatialSystem::makeDirty(registry, leg.footEntity);
	}
}  // namespace drk::Game::Systems
