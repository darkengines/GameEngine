#include "RusherBehaviorSystem.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtx/norm.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Systems/EnemyMath.hpp"
// Components::Enemy holds a unique_ptr<LegRig>; entt's storage needs the
// complete type wherever Enemy's implicit destructor is instantiated (any
// registry.view<Enemy>() use), even though this file never touches legRig.
#include "../../Game/Systems/LegRig.hpp"
#include "../../Game/Systems/SkeletalLegRig.hpp"

namespace drk::Game::Behaviors {
	void RusherBehaviorSystem::fixedUpdate(float deltaTime) {
		// Only the Rusher's bobbing hover reads the shared animation clock;
		// advancing it here (once per substep, before movement) keeps the bob
		// in sync with this frame instead of lagging by one.
		enemySystem.advanceAnimationTime(deltaTime);

		const auto playerPosition = playerSystem.getPosition();
		registry
			.view<Components::Enemy, Spatials::Components::Spatial<Spatials::Components::Relative>>()
			.each([&](entt::entity enemyEntity,
					  Components::Enemy &enemy,
					  Spatials::Components::Spatial<Spatials::Components::Relative> &spatial) {
				if (!enemy.active || enemy.type != Components::EnemyType::Rusher)
					return;

				glm::vec3 position(spatial.position);
				glm::vec3 toPlayer = playerPosition - position;
				toPlayer.y = 0.0f;
				const float distance = glm::length(toPlayer);
				const glm::vec3 direction = distance > 0.01f ? toPlayer / distance : glm::vec3(0.0f);

				// Bobbing hover height, unique to the Rusher.
				const float hover =
					0.6f + std::abs(std::sin(enemySystem.getAnimationTime() * 5.0f + enemy.strafePhase)) * 0.25f;
				position = enemySystem.applyGroundedMovement(position, direction * enemy.speed * deltaTime, hover, deltaTime);

				enemy.contactCooldownLeft = std::max(0.0f, enemy.contactCooldownLeft - deltaTime);
				// True 3D test against the player capsule (feet to head) - the
				// horizontal chase distance ignores height and would deal damage
				// through floors (player standing on an arch above the enemy).
				const float contactDistance2 =
					Systems::distance2ToSegment(position, playerPosition, playerPosition + glm::vec3(0.0f, 1.7f, 0.0f));
				if (contactDistance2 < 1.2f * 1.2f && enemy.contactCooldownLeft <= 0.0f) {
					enemySystem.damagePlayer(enemy.contactDamage);
					enemy.contactCooldownLeft = 0.8f;
				}

				spatial.position = glm::vec4(position, 1.0f);
				Spatials::Systems::SpatialSystem::makeDirty(registry, enemyEntity);
			});
	}
}  // namespace drk::Game::Behaviors
