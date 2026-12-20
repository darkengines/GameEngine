#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <vector>

#include "PlayerSystem.hpp"

namespace drk::Game::Systems {
	// Health pickups placed by the level: bob in place, heal on touch, then
	// sink away and respawn after a delay.
	class PickupSystem {
		public:
			PickupSystem(entt::registry &registry, PlayerSystem &playerSystem);
			void setPickups(const std::vector<entt::entity> &entities);
			void update(float deltaTime);

		protected:
			struct Pickup {
				entt::entity entity = entt::null;
				glm::vec3 basePosition{ 0.0f };
				float respawnLeft = 0.0f;
			};

			static constexpr float healAmount = 35.0f;
			static constexpr float respawnDelay = 20.0f;

			entt::registry &registry;
			PlayerSystem &playerSystem;
			std::vector<Pickup> pickups;
			float animationTime = 0.0f;
	};
}  // namespace drk::Game::Systems
