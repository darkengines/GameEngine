#include "PickupSystem.hpp"

#include <cmath>
#include <glm/gtx/norm.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/Health.hpp"

namespace drk::Game::Systems {
	PickupSystem::PickupSystem(entt::registry &registry, PlayerSystem &playerSystem)
		: registry(registry), playerSystem(playerSystem) {}

	void PickupSystem::setPickups(const std::vector<entt::entity> &entities) {
		pickups.clear();
		for (auto entity : entities) {
			const auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
			pickups.push_back({ entity, glm::vec3(spatial.position), 0.0f });
		}
	}

	void PickupSystem::update(float deltaTime) {
		animationTime += deltaTime;
		const auto playerPosition = playerSystem.getPosition() + glm::vec3(0.0f, 1.0f, 0.0f);
		auto &health = registry.get<Components::Health>(playerSystem.getPlayerEntity());

		for (auto &pickup : pickups) {
			auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(pickup.entity);
			if (pickup.respawnLeft > 0.0f) {
				pickup.respawnLeft -= deltaTime;
				if (pickup.respawnLeft <= 0.0f) {
					spatial.position = glm::vec4(pickup.basePosition, 1.0f);
					Spatials::Systems::SpatialSystem::makeDirty(registry, pickup.entity);
				}
				continue;
			}

			// Bob and spin in place.
			spatial.position =
				glm::vec4(pickup.basePosition + glm::vec3(0.0f, std::sin(animationTime * 2.5f) * 0.15f, 0.0f), 1.0f);
			spatial.rotation = glm::angleAxis(animationTime * 1.5f, glm::vec3(0.0f, 1.0f, 0.0f));
			Spatials::Systems::SpatialSystem::makeDirty(registry, pickup.entity);

			if (health.current < health.max &&
				glm::distance2(glm::vec3(spatial.position), playerPosition) < 1.4f * 1.4f) {
				health.current = std::min(health.max, health.current + healAmount);
				pickup.respawnLeft = respawnDelay;
				spatial.position = glm::vec4(pickup.basePosition - glm::vec3(0.0f, 30.0f, 0.0f), 1.0f);
				Spatials::Systems::SpatialSystem::makeDirty(registry, pickup.entity);
			}
		}
	}
}  // namespace drk::Game::Systems
