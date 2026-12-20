#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <vector>

#include "../../Physics/Systems/PhysicsSystem.hpp"
#include "SkeletalIk.hpp"

namespace drk::Game::Systems {
	struct SkeletalLeg {
		entt::entity extremityBoneEntity = entt::null;
		std::vector<entt::entity> chainBonesTipToRoot;  // see solveIkChain
		entt::entity rootParentEntity = entt::null;
		IkSolverMode solverMode = IkSolverMode::Fabrik;
		int phaseGroup = 0;

		// Root-parent-local direction+length from the chain's fixed anchor
		// to the Extremity, in its original bind pose - cached once at
		// SkeletalLegRig::create() time, before any solve ever touches the
		// chain's rotations, so "where does this foot naturally sit" stays
		// stable across frames instead of drifting from the leg's own
		// already-bent state.
		glm::vec3 restOffsetFromRoot{ 0.0f };
		float totalLength = 0.0f;  // sum of segment lengths, for reach clamping

		glm::vec3 footPosition{ 0.0f };
		glm::vec3 stepFrom{ 0.0f };
		glm::vec3 stepTo{ 0.0f };
		float stepProgress = 1.0f;
	};

	// Procedural walking rig for a real, imported skeleton - the
	// arachnotron's counterpart to LegRig (which drives pooled primitive-box
	// legs for Walker/Centipede). Resolves its legs once, from a model's
	// Assets::Components::ExtremityCollection (built by
	// AssetManager::instantiate()), then every fixedUpdate solves each leg's
	// IK chain (see SkeletalIk.hpp) toward a ground-raycast target using the
	// same gait/step logic as LegRig (foot plants, steps when the ideal
	// position drifts too far, alternating phase groups so not every leg
	// steps at once).
	class SkeletalLegRig {
		public:
			float stepThreshold = 0.5f;
			float stepDuration = 0.18f;
			float stepArcHeight = 0.3f;
			float strideLead = 0.15f;
			std::vector<SkeletalLeg> legs;

			static SkeletalLegRig create(entt::registry &registry, const std::vector<entt::entity> &extremityBoneEntities);

			// Instantly plants every foot at its ideal position (on spawn) -
			// call once, right after create(), before the first update().
			void plantAll(entt::registry &registry, Physics::Systems::PhysicsSystem &physics);

			// Advances the gait and solves every leg's IK chain toward its
			// current target. bodyVelocity leads the ideal foot position the
			// same way LegRig's does, so fast walking doesn't leave feet
			// dragging behind the body.
			void update(entt::registry &registry, Physics::Systems::PhysicsSystem &physics, glm::vec3 bodyVelocity, float deltaTime);

		private:
			glm::vec3 idealFootPosition(entt::registry &registry,
				Physics::Systems::PhysicsSystem &physics,
				const SkeletalLeg &leg,
				glm::vec3 velocity) const;
			bool groupMayStep(int phaseGroup) const;
	};
}  // namespace drk::Game::Systems
