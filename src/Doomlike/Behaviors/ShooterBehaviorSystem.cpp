#include "ShooterBehaviorSystem.hpp"

#include <cmath>
#include <glm/gtx/norm.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
// Components::Enemy holds a unique_ptr<LegRig>; entt's storage needs the
// complete type wherever Enemy's implicit destructor is instantiated (any
// registry.view<Enemy>() use), even though this file never touches legRig.
#include "../../Game/Systems/LegRig.hpp"
#include "../../Game/Systems/SkeletalLegRig.hpp"

namespace drk::Game::Behaviors {
	void ShooterBehaviorSystem::fixedUpdate(float deltaTime) {
		const auto playerPosition = playerSystem.getPosition();
		registry
			.view<Components::Enemy, Spatials::Components::Spatial<Spatials::Components::Relative>>()
			.each([&](entt::entity enemyEntity,
					  Components::Enemy &enemy,
					  Spatials::Components::Spatial<Spatials::Components::Relative> &spatial) {
				if (!enemy.active || enemy.type != Components::EnemyType::Shooter)
					return;

				glm::vec3 position(spatial.position);
				glm::vec3 toPlayer = playerPosition - position;
				toPlayer.y = 0.0f;
				const float distance = glm::length(toPlayer);
				const glm::vec3 direction = distance > 0.01f ? toPlayer / distance : glm::vec3(0.0f);

				constexpr float preferredRange = 12.0f;
				glm::vec3 movement(0.0f);
				if (distance > preferredRange + 3.0f)
					movement += direction;
				else if (distance < preferredRange - 3.0f)
					movement -= direction;
				enemy.strafePhase += deltaTime;
				const glm::vec3 perpendicular(-direction.z, 0.0f, direction.x);
				movement += perpendicular * std::sin(enemy.strafePhase * 1.6f) * 0.9f;

				glm::vec3 moveDelta(0.0f);
				if (glm::length2(movement) > 0.001f)
					moveDelta = glm::normalize(movement) * enemy.speed * deltaTime;
				position = enemySystem.applyGroundedMovement(position, moveDelta, 0.9f, deltaTime);

				enemy.fireCooldownLeft -= deltaTime;
				if (enemy.fireCooldownLeft <= 0.0f && distance < 26.0f) {
					enemySystem.fireEnemyProjectile(
						position + glm::vec3(0.0f, 0.4f, 0.0f), playerPosition + glm::vec3(0.0f, 1.2f, 0.0f));
					enemy.fireCooldownLeft = 2.2f;
				}

				spatial.position = glm::vec4(position, 1.0f);
				Spatials::Systems::SpatialSystem::makeDirty(registry, enemyEntity);
			});
	}
}  // namespace drk::Game::Behaviors
