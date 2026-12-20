#include "WaveSystem.hpp"

#include <fmt/format.h>

#include "../Components/Health.hpp"

namespace drk::Game::Systems {
	WaveSystem::WaveSystem(entt::registry &registry, EnemySystem &enemySystem, PlayerSystem &playerSystem)
		: registry(registry), enemySystem(enemySystem), playerSystem(playerSystem) {}

	void WaveSystem::update(float deltaTime) {
		const auto &health = registry.get<Components::Health>(playerSystem.getPlayerEntity());
		if (health.current <= 0.0f) {
			resetRun();
			return;
		}

		switch (state) {
			case State::Intermission: {
				intermissionLeft -= deltaTime;
				if (intermissionLeft <= 0.0f) {
					wave++;
					startWave();
					state = State::Fighting;
				}
				break;
			}
			case State::Fighting: {
				if (enemySystem.activeCount() == 0) {
					state = State::Intermission;
					intermissionLeft = 3.0f;
				}
				break;
			}
		}
	}

	void WaveSystem::startWave() {
		const int enemyCount = 3 + 2 * wave;
		const float difficultyScale = 1.0f + 0.08f * static_cast<float>(wave - 1);
		for (int index = 0; index < enemyCount; index++) {
			auto type = (index % 10) < 7 ? Components::EnemyType::Rusher : Components::EnemyType::Shooter;
			// IK creatures join later waves: walkers from wave 3, wall-climbing
			// centipedes from wave 5.
			if (wave >= 5 && index % 8 == 5)
				type = Components::EnemyType::Centipede;
			else if (wave >= 3 && index % 5 == 3)
				type = Components::EnemyType::Walker;
			const auto &spawnPoint = spawnPoints[nextSpawnPoint % spawnPoints.size()];
			nextSpawnPoint++;
			// Small per-index offset so simultaneous spawns do not stack.
			const glm::vec3 offset(static_cast<float>(index % 3) - 1.0f, 0.0f, static_cast<float>(index % 2));
			enemySystem.spawn(type, spawnPoint + offset, difficultyScale);
		}
	}

	void WaveSystem::setSpawnPoints(std::vector<glm::vec3> points) {
		if (!points.empty()) {
			spawnPoints = std::move(points);
			nextSpawnPoint = 0;
		}
	}

	void WaveSystem::resetRun() {
		enemySystem.parkAll();
		enemySystem.score = 0;
		playerSystem.resetPlayer(playerSpawnPosition);
		wave = 0;
		state = State::Intermission;
		intermissionLeft = 3.0f;
	}

	std::string WaveSystem::statusText() const {
		const auto &health = registry.get<Components::Health>(playerSystem.getPlayerEntity());
		if (state == State::Intermission) {
			return fmt::format("drk doomlike | [{}] | HP {:.0f} | Wave {} in {:.1f}s | Score {}",
				playerSystem.getWeaponName(),
				health.current,
				wave + 1,
				intermissionLeft,
				enemySystem.score);
		}
		return fmt::format("drk doomlike | [{}] | HP {:.0f} | Wave {} | Enemies {} | Score {}",
			playerSystem.getWeaponName(),
			health.current,
			wave,
			enemySystem.activeCount(),
			enemySystem.score);
	}
}  // namespace drk::Game::Systems
