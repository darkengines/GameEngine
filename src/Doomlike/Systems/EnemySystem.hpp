#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <vector>

#include "../../Assets/AssetManager.hpp"
#include "../../Engine/EngineState.hpp"
#include "../Components/Enemy.hpp"
#include "../../Game/Prefabs/PrefabFactory.hpp"
#include "PlayerSystem.hpp"

namespace drk::Game::Systems {
	// Owns enemy pooling/creation and the mechanics shared across enemy
	// types (projectile flight, hit detection, damage/death, contact-damage
	// helpers, the grounded-movement helper used by Rusher/Shooter). Per-type
	// AI (deciding *how* each type moves/attacks) lives in the
	// Game::Behaviors::*BehaviorSystem classes instead - see
	// Behaviors/{Rusher,Shooter,Walker,Centipede}BehaviorSystem.hpp - which
	// call back into this class's public helpers rather than duplicating the
	// physics/geometry mechanics.
	class EnemySystem {
		public:
			EnemySystem(entt::registry &registry,
				Engine::EngineState &engineState,
				Prefabs::PrefabFactory &prefabFactory,
				PlayerSystem &playerSystem,
				Assets::AssetManager &assetManager);

			// Pre-creates the pools; call once at startup.
			void initialize();
			void setObstacles(std::vector<glm::vec4> obstacleDiscs) { obstacles = std::move(obstacleDiscs); }
			bool spawn(Components::EnemyType type, glm::vec3 position, float difficultyScale);
			// Flash-color decay + projectile flight + hit detection, for every
			// active enemy regardless of type. Call after the per-type behavior
			// systems have moved enemies this substep.
			void update(float deltaTime);
			// Advances the shared animation clock (currently only the Rusher's
			// bobbing hover reads it). Call once per substep, before the
			// per-type behaviors run, so the bob is not a frame behind.
			void advanceAnimationTime(float deltaTime) { animationTime += deltaTime; }
			void parkAll();
			int activeCount() const;
			int score = 0;

			// --- Shared helpers for the per-type behavior systems ---
			float getAnimationTime() const { return animationTime; }
			const std::vector<glm::vec4> &getObstacles() const { return obstacles; }
			PlayerSystem &getPlayerSystem() { return playerSystem; }
			void damagePlayer(float damage);
			void fireEnemyProjectile(glm::vec3 from, glm::vec3 towards);
			// Wall-slide movement + step-capped terrain following + obstacle-disc
			// avoidance + arena bounds: the physics/geometry mechanics shared by
			// Rusher and Shooter (Walker uses its own bespoke version with
			// different constants; Centipede climbs walls on purpose and does
			// not use this at all). `hover` is the desired height above the
			// ground the caller wants to ride at.
			glm::vec3 applyGroundedMovement(glm::vec3 position, glm::vec3 moveDelta, float hover, float deltaTime) const;

		protected:
			static constexpr size_t rusherPoolSize = 20;
			static constexpr size_t shooterPoolSize = 10;
			static constexpr size_t walkerPoolSize = 4;
			static constexpr size_t centipedePoolSize = 3;
			static constexpr size_t enemyProjectilePoolSize = 16;
			static constexpr float arenaBound = 19.0f;

			struct EnemyProjectile {
				entt::entity entity = entt::null;
				bool active = false;
				glm::vec3 velocity{ 0.0f };
				float age = 0.0f;
			};

			entt::registry &registry;
			Engine::EngineState &engineState;
			Prefabs::PrefabFactory &prefabFactory;
			PlayerSystem &playerSystem;
			Assets::AssetManager &assetManager;
			std::vector<entt::entity> enemies;
			std::vector<EnemyProjectile> enemyProjectiles;
			std::vector<glm::vec4> obstacles;  // xz center + radius in .w
			float animationTime = 0.0f;

			void createWalker();
			void createCentipede();
			void updateEnemyProjectiles(glm::vec3 playerPosition, float deltaTime);
			void checkPlayerProjectileHits();
			// Area damage with linear falloff + submunition spawning.
			void explode(glm::vec3 position, ProjectileSlot &slot);
			void takeDamage(entt::entity enemyEntity, Components::Enemy &enemy, float damage);
			void park(entt::entity enemyEntity, Components::Enemy &enemy);
			void setEnemyMaterialColor(const Components::Enemy &enemy, glm::vec4 color);
			void moveEnemy(entt::entity enemyEntity, glm::vec3 targetPosition);
	};
}  // namespace drk::Game::Systems
