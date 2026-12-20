#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <string>
#include <vector>

#include "../../Game/Prefabs/PrefabFactory.hpp"
#include "PlayerSystem.hpp"

namespace drk::Game::Systems {
	// Procedural runner phase 1: a pooled ring of static chunks plus an
	// elastic kill plane. Later motif grammar can fill each chunk without
	// changing the lifetime model.
	class RunnerSystem {
		public:
			RunnerSystem(entt::registry &registry, Prefabs::PrefabFactory &prefabFactory, PlayerSystem &playerSystem);
			void initialize(uint32_t seed = 1337);
			void resetRun();
			void update(float deltaTime);
			std::string statusText() const;
			glm::vec3 getPlayerSpawn() const { return playerSpawn; }

		protected:
			struct Chunk {
				float startZ = 0.0f;
				uint32_t serial = 0;
				std::vector<entt::entity> entities;
			};

			entt::registry &registry;
			Prefabs::PrefabFactory &prefabFactory;
			PlayerSystem &playerSystem;
			std::vector<Chunk> chunks;
			entt::entity killWallEntity = entt::null;
			uint32_t seed = 1337;
			uint32_t nextChunkSerial = 0;
			float killPlaneZ = 26.0f;
			float distanceTravelled = 0.0f;
			float bestDistance = 0.0f;
			glm::vec3 playerSpawn{ 0.0f, 1.0f, 8.0f };

			void createChunk(Chunk &chunk, float startZ, uint32_t serial);
			void placeChunk(Chunk &chunk, float startZ);
			void configureChunk(Chunk &chunk);
			void moveEntity(entt::entity entity, glm::vec3 position);
			void parkEntity(entt::entity entity);
			float leadingChunkStart() const;
	};
}  // namespace drk::Game::Systems
