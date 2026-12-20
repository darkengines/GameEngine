#include "WalkerBehaviorSystem.hpp"

#include <algorithm>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/norm.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Systems/EnemyMath.hpp"
#include "../../Game/Systems/LegRig.hpp"
#include "../../Game/Systems/SkeletalLegRig.hpp"

namespace drk::Game::Behaviors {
	namespace {
		// Yaw is still a guess for the loaded model; retune it if the model
		// faces sideways (see EnemySystem::createWalker for the model's
		// scale/path notes).
		constexpr float walkerModelYawOffsetRadians = 0.0f;
	}  // namespace

	void WalkerBehaviorSystem::fixedUpdate(float deltaTime) {
		auto &physics = playerSystem.getPhysics();
		const auto playerPosition = playerSystem.getPosition();
		registry
			.view<Components::Enemy, Spatials::Components::Spatial<Spatials::Components::Relative>>()
			.each([&](entt::entity enemyEntity,
					  Components::Enemy &enemy,
					  Spatials::Components::Spatial<Spatials::Components::Relative> &spatial) {
				if (!enemy.active || enemy.type != Components::EnemyType::Walker)
					return;

				glm::vec3 position(spatial.position);
				glm::vec3 toPlayer = playerPosition - position;
				toPlayer.y = 0.0f;
				const float distance = glm::length(toPlayer);
				const glm::vec3 direction = distance > 0.01f ? toPlayer / distance : glm::vec3(0.0f);

				// Slide along walls instead of walking into their footprint
				// (whose top the ground ray would then adopt - the accidental
				// wall-climb bug).
				{
					auto delta = direction * enemy.speed * deltaTime;
					const auto hit = physics.raycastStatic(
						position + glm::vec3(0.0f, 0.2f, 0.0f), direction, glm::length(delta) + 0.9f);
					if (hit.has_value() && hit->distance < glm::length(delta) + 0.85f) {
						auto wallNormal = hit->normal;
						wallNormal.y = 0.0f;
						if (glm::length2(wallNormal) > 0.001f) {
							wallNormal = glm::normalize(wallNormal);
							delta -= wallNormal * glm::dot(delta, wallNormal);
						} else {
							delta = glm::vec3(0.0f);
						}
					}
					position += delta;
				}
				for (const auto &obstacle : enemySystem.getObstacles()) {
					glm::vec2 delta(position.x - obstacle.x, position.z - obstacle.y);
					const float minDistance = obstacle.w + 1.0f;
					if (glm::length2(delta) > 0.0001f && glm::length2(delta) < minDistance * minDistance) {
						const auto pushed = glm::normalize(delta) * minDistance;
						position.x = obstacle.x + pushed.x;
						position.z = obstacle.y + pushed.y;
					}
				}
				constexpr float arenaBound = 19.0f;
				position.x = std::clamp(position.x, -arenaBound, arenaBound);
				position.z = std::clamp(position.z, -arenaBound, arenaBound);

				// Body rides above the ground at leg height; the step cap
				// prevents adopting wall tops as floor (max walkable step ~0.55).
				constexpr float walkerMaxStepUp = 0.55f;
				const float walkerFeet = position.y - 0.95f;
				const auto ground = physics.raycastStatic(
					position + glm::vec3(0.0f, walkerMaxStepUp + 0.1f - 0.95f, 0.0f), { 0.0f, -1.0f, 0.0f }, 6.0f);
				float walkerGround = walkerFeet;
				if (ground.has_value() && ground->position.y <= walkerFeet + walkerMaxStepUp)
					walkerGround = ground->position.y;
				position.y = glm::mix(position.y, walkerGround + 0.95f, std::min(10.0f * deltaTime, 1.0f));

				spatial.position = glm::vec4(position, 1.0f);
				if (glm::length2(direction) > 0.001f) {
					spatial.rotation = glm::quatLookAt(direction, glm::vec3(0.0f, 1.0f, 0.0f)) *
						glm::angleAxis(walkerModelYawOffsetRadians, glm::vec3(0.0f, 1.0f, 0.0f));
				}
				Spatials::Systems::SpatialSystem::makeDirty(registry, enemyEntity);

				enemy.contactCooldownLeft = std::max(0.0f, enemy.contactCooldownLeft - deltaTime);
				// 3D capsule test, like the rusher: no damage through floors above.
				const float contactDistance2 =
					Systems::distance2ToSegment(position, playerPosition, playerPosition + glm::vec3(0.0f, 1.7f, 0.0f));
				if (contactDistance2 < 1.5f * 1.5f && enemy.contactCooldownLeft <= 0.0f) {
					enemySystem.damagePlayer(enemy.contactDamage);
					enemy.contactCooldownLeft = 1.0f;
				}

				// Centipede uses the pooled-primitive procedural rig; the
				// walker (arachnotron) uses the real-skeleton one instead,
				// driving Extremity chains via IK (see SkeletalLegRig.hpp) -
				// its baked walk_forward clip is never expanded to begin
				// with (see EnemySystem::createWalker's includeAnimations
				// argument), so nothing else moves these bones.
				if (enemy.skeletalLegRig)
					enemy.skeletalLegRig->update(registry, physics, direction * enemy.speed, deltaTime);
			});
	}
}  // namespace drk::Game::Behaviors
