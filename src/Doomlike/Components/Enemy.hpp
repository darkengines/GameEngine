#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace drk::Game::Systems {
	class LegRig;
	class SkeletalLegRig;
}

namespace drk::Game::Components {
	enum class EnemyType {
		Rusher,    // homes at the player, damages on contact
		Shooter,   // keeps range, strafes, fires dodgeable projectiles
		Walker,    // loaded skinned-mesh model (EnemySystem::createWalker), slow and tanky (wave 3+)
		Centipede, // three chained cubes on IK legs, climbs walls (wave 5+)
	};

	struct Enemy {
		EnemyType type = EnemyType::Rusher;
		bool active = false;
		float hp = 60.0f;
		float maxHp = 60.0f;
		float speed = 7.0f;
		float contactDamage = 15.0f;
		float contactCooldownLeft = 0.0f;
		float fireCooldownLeft = 0.0f;
		float strafePhase = 0.0f;
		float flashTimeLeft = 0.0f;
		int scoreValue = 100;
		// Material entities owned by this enemy instance, used for hit flashes
		// (one per body segment for multi-segment enemies).
		std::vector<entt::entity> materialEntities;
		glm::vec4 baseColor{ 1.0f };
		// Body segments participating in hit detection (self included for
		// single-segment types; head first for the centipede).
		std::vector<entt::entity> segments;
		float hitRadius = 0.7f;
		// Every pooled visual belonging to this enemy (segments + leg pieces),
		// parked together.
		std::vector<entt::entity> parts;
		// Procedural leg rig for the Centipede (pooled primitive-box legs -
		// see Game/Systems/LegRig.hpp). Null for the Walker.
		std::unique_ptr<Systems::LegRig> legRig;
		// Procedural leg rig for the Walker's loaded arachnotron skeleton
		// (real bones, IK-solved via Extremity chains - see Game/Systems/
		// SkeletalLegRig.hpp). Null for every other type, and null for the
		// Walker if its model has no Extremitys.
		std::unique_ptr<Systems::SkeletalLegRig> skeletalLegRig;
		// Surface crawling state (centipede): current surface normal and the
		// movement direction within the surface plane (head), plus one normal
		// per body segment so a body straddling floor and wall stays coherent.
		glm::vec3 surfaceNormal{ 0.0f, 1.0f, 0.0f };
		glm::vec3 heading{ 0.0f, 0.0f, 1.0f };
		std::vector<glm::vec3> segmentNormals;
		// Breadcrumb trail of head positions (oldest first): body segments are
		// placed at arc-length spacing along this path so they always follow
		// single-file through turns and over edges.
		std::vector<glm::vec3> trail;
		// Anti-stuck watchdog (centipede): when the distance to the player
		// stops improving, take a lateral detour; repeated failures force a
		// recovery back to the floor.
		float bestPlayerDistance = 1000000.0f;
		float progressTimer = 0.0f;
		float detourTimeLeft = 0.0f;
		int detourCount = 0;
		glm::vec3 detourHeading{ 0.0f };
		float floorRecoveryLeft = 0.0f;
	};
}  // namespace drk::Game::Components
