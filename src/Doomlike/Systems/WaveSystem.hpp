#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "EnemySystem.hpp"
#include "PlayerSystem.hpp"

namespace drk::Game::Systems {
	// Arena game loop: waves of enemies spawned from fixed points with a short
	// intermission between them; player death resets to wave one.
	class WaveSystem {
		public:
			WaveSystem(entt::registry &registry, EnemySystem &enemySystem, PlayerSystem &playerSystem);
			void update(float deltaTime);
			std::string statusText() const;
			// Level-authored configuration (defaults: arena corners / origin).
			void setSpawnPoints(std::vector<glm::vec3> points);
			void setPlayerSpawn(glm::vec3 position) { playerSpawnPosition = position; }
			glm::vec3 getPlayerSpawn() const { return playerSpawnPosition; }

		protected:
			enum class State { Intermission, Fighting };

			entt::registry &registry;
			EnemySystem &enemySystem;
			PlayerSystem &playerSystem;
			State state = State::Intermission;
			int wave = 0;
			float intermissionLeft = 3.0f;
			std::vector<glm::vec3> spawnPoints{
				{ -16.0f, 1.0f, -16.0f },
				{ 16.0f, 1.0f, -16.0f },
				{ -16.0f, 1.0f, 16.0f },
				{ 16.0f, 1.0f, 16.0f },
			};
			size_t nextSpawnPoint = 0;
			glm::vec3 playerSpawnPosition{ 0.0f, 1.0f, 12.0f };

			void startWave();
			void resetRun();
	};
}  // namespace drk::Game::Systems
