#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <random>
#include <vector>

#include "../../Engine/EngineState.hpp"
#include "../../Physics/Systems/PhysicsSystem.hpp"
#include "../Components/Player.hpp"
#include "../Controllers/GameInputController.hpp"
#include "../../Game/Prefabs/PrefabFactory.hpp"
#include "Weapons.hpp"

namespace drk::Game::Systems {
	// One pooled projectile in flight (or parked in the hidden pit). All
	// gameplay parameters are stamped at fire time from the WeaponDef.
	struct ProjectileSlot {
		entt::entity entity = entt::null;
		glm::vec3 restPosition{ 0.0f };
		bool active = false;
		float age = 0.0f;
		float damage = 0.0f;
		int pierceLeft = 0;
		float pierceFalloff = 0.5f;
		entt::entity lastHitEnemy = entt::null;
		float explosionRadius = 0.0f;
		float explosionDamage = 0.0f;
		float fuseLeft = 0.0f;
		bool hasFuse = false;
		int submunitions = 0;
		bool explodeOnStop = false;
		float firedSpeed = 0.0f;
		bool explodeRequested = false;
		// Segment start for swept hit tests of fast projectiles.
		glm::vec3 previousPosition{ 0.0f };
	};

	struct ProjectilePool {
		float radius = 0.15f;
		std::vector<ProjectileSlot> slots;
		size_t next = 0;
	};

	// Drives the single player character: quake-style ground/air acceleration,
	// jump and dash on a Jolt CharacterVirtual capsule, camera mirroring, and
	// the whole pooled-projectile arsenal (see Weapons.hpp).
	class PlayerSystem {
		public:
			PlayerSystem(entt::registry &registry,
				Engine::EngineState &engineState,
				Physics::Systems::PhysicsSystem &physicsSystem,
				Prefabs::PrefabFactory &prefabFactory);
			entt::entity createPlayer(glm::vec3 position);
			// Mouse look, applied per rendered frame for latency.
			void handleLook(const Controllers::InputSnapshot &input);
			// Movement + weapons, applied per fixed physics substep.
			void fixedUpdate(const Controllers::InputSnapshot &input, float deltaTime);
			// Writes eye position + orientation into the camera entity. The eye
			// position is interpolated between the two last physics states by
			// interpolationAlpha (fixed-step accumulator remainder) so movement
			// stays smooth at render rates that beat against the 60Hz physics.
			void syncCamera(float interpolationAlpha);
			glm::vec3 getPosition() const;
			entt::entity getPlayerEntity() const { return playerEntity; }
			Physics::Systems::PhysicsSystem &getPhysics() { return physicsSystem; }
			std::vector<ProjectilePool> &getPools() { return pools; }
			const char *getWeaponName() const;
			// Returns a projectile to its resting spot in the hidden pit.
			void parkProjectile(ProjectileSlot &slot);
			// Fired by grenade explosions: a cone of pellets from the blast.
			void spawnSubmunitions(glm::vec3 origin, int count);
			// Respawn: teleports the character, clears velocity, restores health.
			void resetPlayer(glm::vec3 position);

		protected:
			entt::registry &registry;
			Engine::EngineState &engineState;
			Physics::Systems::PhysicsSystem &physicsSystem;
			Prefabs::PrefabFactory &prefabFactory;
			entt::entity playerEntity = entt::null;
			JPH::Ref<JPH::CharacterVirtual> character;
			// Character positions bracketing the current render time.
			glm::vec3 previousCharacterPosition{ 0.0f };
			glm::vec3 currentCharacterPosition{ 0.0f };
			std::vector<ProjectilePool> pools;
			std::minstd_rand randomEngine{ 1337 };

			// Pre-creates all projectile entities (and their resting pit) below
			// the arena so firing never allocates entities or GPU resources.
			void initializeProjectilePools();
			void fire(Components::Player &player);
			void fireOne(ProjectilePool &pool, const WeaponDef &weapon, glm::vec3 position, glm::vec3 velocity);
			void updateProjectiles(float deltaTime);
			float randomSymmetric();
	};
}  // namespace drk::Game::Systems
