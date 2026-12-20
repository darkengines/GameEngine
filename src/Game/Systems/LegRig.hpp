#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>
#include <vector>

#include "../../Physics/Systems/PhysicsSystem.hpp"
#include "../Prefabs/PrefabFactory.hpp"

namespace drk::Game::Systems {
	// One procedural leg: hip anchored to a parent segment entity, foot planted
	// on the surface via raycasts, knee solved analytically (two-bone IK).
	struct RigLeg {
		entt::entity parentSegment = entt::null;
		glm::vec3 hipOffset{ 0.0f };   // parent-local
		glm::vec3 outDirection{ 0.0f };// parent-local, sideways reach for the foot
		int phaseGroup = 0;            // alternating gait groups

		glm::vec3 footPosition{ 0.0f };
		glm::vec3 stepFrom{ 0.0f };
		glm::vec3 stepTo{ 0.0f };
		float stepProgress = 1.0f;

		entt::entity upperEntity = entt::null;
		entt::entity lowerEntity = entt::null;
		entt::entity footEntity = entt::null;
	};

	// Procedural walking rig shared by the walker and centipede enemies.
	// Owns only logic; the visual entities are pooled primitives created by
	// the enemy system through PrefabFactory.
	class LegRig {
		public:
			float upperLength = 0.5f;
			float lowerLength = 0.5f;
			float outReach = 0.55f;    // lateral distance from hip to ideal foot
			float stepThreshold = 0.45f;
			float stepDuration = 0.12f;
			float stepArcHeight = 0.25f;
			float strideLead = 0.18f;  // seconds of velocity the foot leads by
			std::vector<RigLeg> legs;

			// Creates the three visuals of a leg and returns it (caller pushes
			// it into `legs` and tracks the entities for pooling/parking).
			static RigLeg createLeg(Prefabs::PrefabFactory &factory,
				entt::entity parentSegment,
				glm::vec3 hipOffset,
				glm::vec3 outDirection,
				int phaseGroup,
				glm::vec3 parkPosition,
				float thickness,
				glm::vec4 color);

			// Instantly plants every foot at its ideal position (on spawn).
			// Each leg derives its surface normal from its parent segment's up
			// axis, so multi-segment bodies straddling two surfaces work.
			void plantAll(entt::registry &registry, Physics::Systems::PhysicsSystem &physics);

			// Advances the gait, solves the IK and places the leg visuals.
			void update(entt::registry &registry,
				Physics::Systems::PhysicsSystem &physics,
				glm::vec3 velocity,
				float deltaTime);

		protected:
			glm::vec3 idealFootPosition(entt::registry &registry,
				Physics::Systems::PhysicsSystem &physics,
				const RigLeg &leg,
				glm::vec3 surfaceNormal,
				glm::vec3 velocity) const;
			bool groupMayStep(int phaseGroup) const;
			void placeVisuals(entt::registry &registry, const RigLeg &leg, glm::vec3 hip, glm::vec3 knee, glm::vec3 surfaceNormal);
	};
}  // namespace drk::Game::Systems
