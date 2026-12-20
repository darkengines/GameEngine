#include "SkeletalLegRig.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>

#include "../../Assets/Components/Extremity.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"

namespace drk::Game::Systems {
	namespace {
		using drk::Spatials::Components::Relative;
		using drk::Spatials::Components::Spatial;
	}  // namespace

	SkeletalLegRig SkeletalLegRig::create(entt::registry &registry, const std::vector<entt::entity> &extremityBoneEntities) {
		SkeletalLegRig rig;
		int phaseGroup = 0;
		for (auto extremityBone : extremityBoneEntities) {
			const auto &extremity = registry.get<Assets::Components::Extremity>(extremityBone);

			SkeletalLeg leg;
			leg.extremityBoneEntity = extremityBone;
			leg.solverMode = extremity.solverMode;
			leg.phaseGroup = phaseGroup++ % 2;

			entt::entity current = extremityBone;
			for (int i = 0; i < extremity.chainLength && current != entt::null; i++) {
				leg.chainBonesTipToRoot.push_back(current);
				current = registry.get<Nodes::Components::Node>(current).parent;
			}
			leg.rootParentEntity = current;

			// Bind-pose rest offset + total reach, in world units, scaled by
			// (and expressed relative to) rootParentEntity's own current
			// rotation/scale - computed once here, before any solve ever
			// touches these bones' rotations (see
			// SkeletalLeg::restOffsetFromRoot). idealFootPosition() later
			// rotates this by rootRotation alone (no extra scale factor), so
			// it must already be in world units, not raw bind-pose ones - a
			// loaded model's root is typically rescaled from its source
			// file's raw units (e.g. the arachnotron's ~438-unit-tall model
			// down to ~1.75m).
			const auto [rootPosition, rootRotation, rootScale] = computeCurrentWorldTransform(registry, current);
			glm::vec3 offset(0.0f);
			glm::quat rotation = glm::identity<glm::quat>();
			glm::vec3 scale = rootScale;
			for (auto it = leg.chainBonesTipToRoot.rbegin(); it != leg.chainBonesTipToRoot.rend(); ++it) {
				const auto &relative = registry.get<Spatial<Relative>>(*it);
				const auto scaledLocalOffset = scale * glm::vec3(relative.position);
				offset += rotation * scaledLocalOffset;
				rotation = rotation * relative.rotation;
				scale *= glm::vec3(relative.scale);
				leg.totalLength += glm::length(scaledLocalOffset);
			}
			leg.restOffsetFromRoot = offset;

			rig.legs.push_back(std::move(leg));
		}
		return rig;
	}

	glm::vec3 SkeletalLegRig::idealFootPosition(entt::registry &registry,
		Physics::Systems::PhysicsSystem &physics,
		const SkeletalLeg &leg,
		glm::vec3 velocity) const {
		const auto [rootPosition, rootRotation, rootScale] = computeCurrentWorldTransform(registry, leg.rootParentEntity);
		const auto anchor = rootPosition + rootRotation * leg.restOffsetFromRoot + velocity * strideLead;

		// Project the anchor onto the ground below it. Reject hits far below
		// the body plane, same reasoning as LegRig::idealFootPosition (an
		// edge would otherwise plant the foot at the bottom of a cliff and
		// visually tear the leg apart).
		constexpr float castStart = 0.6f;
		const auto hit =
			physics.raycastStatic(anchor + glm::vec3(0.0f, castStart, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), castStart + leg.totalLength * 0.6f + 0.4f);
		if (hit.has_value())
			return hit->position;
		return anchor - glm::vec3(0.0f, leg.totalLength * 0.5f, 0.0f);
	}

	bool SkeletalLegRig::groupMayStep(int phaseGroup) const {
		for (const auto &leg : legs) {
			if (leg.phaseGroup != phaseGroup && leg.stepProgress < 1.0f)
				return false;
		}
		return true;
	}

	void SkeletalLegRig::plantAll(entt::registry &registry, Physics::Systems::PhysicsSystem &physics) {
		for (auto &leg : legs) {
			leg.footPosition = idealFootPosition(registry, physics, leg, glm::vec3(0.0f));
			leg.stepProgress = 1.0f;
		}
	}

	void SkeletalLegRig::update(entt::registry &registry,
		Physics::Systems::PhysicsSystem &physics,
		glm::vec3 bodyVelocity,
		float deltaTime) {
		for (auto &leg : legs) {
			const auto [rootPosition, rootRotation, rootScale] = computeCurrentWorldTransform(registry, leg.rootParentEntity);

			if (leg.stepProgress < 1.0f) {
				leg.stepProgress = std::min(leg.stepProgress + deltaTime / stepDuration, 1.0f);
				const float arc = std::sin(leg.stepProgress * glm::pi<float>()) * stepArcHeight;
				leg.footPosition = glm::mix(leg.stepFrom, leg.stepTo, leg.stepProgress) + glm::vec3(0.0f, arc, 0.0f);
			} else {
				const auto ideal = idealFootPosition(registry, physics, leg, bodyVelocity);
				const float drift = glm::distance(leg.footPosition, ideal);
				const bool overstretched = glm::distance(rootPosition, leg.footPosition) > leg.totalLength * 0.98f;
				if ((drift > stepThreshold && groupMayStep(leg.phaseGroup)) || drift > leg.totalLength || overstretched) {
					leg.stepFrom = leg.footPosition;
					leg.stepTo = ideal;
					leg.stepProgress = 0.0f;
				}
			}

			// Never solve toward an unreachable target: clamp the foot to
			// the chain's reachable sphere (solveIkChain also clamps
			// internally, but keeping leg.footPosition itself consistent
			// avoids the step/drift logic above chasing a point the chain
			// can never actually reach).
			const auto rootToFoot = leg.footPosition - rootPosition;
			const float footDistance = glm::length(rootToFoot);
			if (footDistance > leg.totalLength)
				leg.footPosition = rootPosition + rootToFoot * (leg.totalLength / footDistance);

			solveIkChain(registry,
				leg.chainBonesTipToRoot,
				leg.rootParentEntity,
				rootPosition,
				rootRotation,
				rootScale,
				leg.footPosition,
				leg.solverMode);
		}
	}
}  // namespace drk::Game::Systems
