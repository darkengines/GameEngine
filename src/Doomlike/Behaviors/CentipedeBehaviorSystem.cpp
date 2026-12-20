#include "CentipedeBehaviorSystem.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtx/norm.hpp>

#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Systems/EnemyMath.hpp"
#include "../../Game/Systems/LegRig.hpp"
#include "../../Game/Systems/SkeletalLegRig.hpp"

namespace drk::Game::Behaviors {
	void CentipedeBehaviorSystem::fixedUpdate(float deltaTime) {
		auto &physics = playerSystem.getPhysics();
		const auto playerPosition = playerSystem.getPosition();
		registry
			.view<Components::Enemy, Spatials::Components::Spatial<Spatials::Components::Relative>>()
			.each([&](entt::entity enemyEntity,
					  Components::Enemy &enemy,
					  Spatials::Components::Spatial<Spatials::Components::Relative> &headSpatial) {
				if (!enemy.active || enemy.type != Components::EnemyType::Centipede)
					return;

				auto &normal = enemy.surfaceNormal;
				glm::vec3 headPosition(headSpatial.position);

				// Anti-stuck watchdog: when the distance to the player stops
				// improving, take a lateral detour; after repeated failures
				// crawl back to the floor and start over (cheap substitute for
				// pathfinding).
				const float playerDistance = glm::distance(headPosition, playerPosition);
				if (playerDistance < enemy.bestPlayerDistance - 0.5f) {
					enemy.bestPlayerDistance = playerDistance;
					enemy.progressTimer = 0.0f;
					enemy.detourCount = 0;
				} else {
					enemy.progressTimer += deltaTime;
				}
				if (enemy.detourTimeLeft <= 0.0f && enemy.floorRecoveryLeft <= 0.0f && enemy.progressTimer > 3.0f) {
					enemy.progressTimer = 0.0f;
					enemy.detourCount++;
					if (enemy.detourCount >= 3) {
						enemy.floorRecoveryLeft = 2.0f;
						enemy.detourCount = 0;
					} else {
						enemy.detourTimeLeft = 1.6f;
						const float side = std::fmod(enemy.strafePhase + static_cast<float>(enemy.detourCount), 2.0f) < 1.0f
							? 1.0f
							: -1.0f;
						enemy.detourHeading = glm::normalize(glm::cross(normal, enemy.heading)) * side;
					}
				}

				// Steer toward the player (or the detour) within the surface plane.
				glm::vec3 steerTarget = playerPosition - headPosition;
				if (enemy.detourTimeLeft > 0.0f) {
					enemy.detourTimeLeft -= deltaTime;
					steerTarget = enemy.detourHeading;
				}
				if (enemy.floorRecoveryLeft > 0.0f) {
					// Forced floor recovery: flatten the frame and walk toward the player.
					enemy.floorRecoveryLeft -= deltaTime;
					normal = glm::normalize(glm::mix(normal, glm::vec3(0.0f, 1.0f, 0.0f), std::min(5.0f * deltaTime, 1.0f)));
					enemy.bestPlayerDistance = 1000000.0f;
				}
				const auto planarSteer = Systems::projectOnPlane(steerTarget, normal);
				if (glm::length2(planarSteer) > 0.01f) {
					const auto desired = glm::normalize(planarSteer);
					enemy.heading = glm::normalize(glm::mix(enemy.heading, desired, std::min(4.0f * deltaTime, 1.0f)));
				}

				// Whisker: an obstacle ahead becomes the new walking surface
				// (walls!). Downward-facing surfaces (ramp undersides, ceilings)
				// are refused - adopting them tumbles the frame; glance along
				// them instead.
				const auto whisker = physics.raycastStatic(headPosition + normal * 0.3f, enemy.heading, 1.0f);
				if (whisker.has_value() && glm::dot(whisker->normal, normal) < 0.95f) {
					const auto newNormal = whisker->normal;
					if (newNormal.y > -0.2f && enemy.floorRecoveryLeft <= 0.0f) {
						// Climb direction: the old surface normal projected on the new plane.
						const auto climb = Systems::projectOnPlane(normal, newNormal);
						if (glm::length2(climb) > 0.001f)
							enemy.heading = glm::normalize(climb);
						normal = newNormal;
					} else {
						// Slide along the refused surface.
						const auto slide = Systems::projectOnPlane(enemy.heading, newNormal);
						if (glm::length2(slide) > 0.001f)
							enemy.heading = glm::normalize(Systems::projectOnPlane(glm::normalize(slide), normal));
					}
				}

				headPosition += enemy.heading * enemy.speed * deltaTime;

				// Stick to the surface below (in surface space).
				const auto stick = physics.raycastStatic(headPosition + normal * 0.7f, -normal, 2.2f);
				if (stick.has_value()) {
					headPosition = stick->position + normal * 0.5f;
					normal = glm::normalize(glm::mix(normal, stick->normal, std::min(10.0f * deltaTime, 1.0f)));
				} else {
					// Walked past an edge: wrap the surface frame around it - the
					// old forward becomes the new "down is behind me" normal and
					// the body crawls down the far face instead of gliding
					// through the air.
					const auto oldNormal = normal;
					const float wrap = std::min(6.0f * deltaTime, 1.0f);
					normal = glm::normalize(glm::mix(normal, enemy.heading, wrap));
					enemy.heading = glm::normalize(glm::mix(enemy.heading, -oldNormal, wrap));
					headPosition -= oldNormal * enemy.speed * 0.5f * deltaTime;
				}
				enemy.heading = glm::normalize(Systems::projectOnPlane(enemy.heading, normal));
				enemy.segmentNormals[0] = normal;

				headSpatial.position = glm::vec4(headPosition, 1.0f);
				headSpatial.rotation = glm::quatLookAt(enemy.heading, normal);
				Spatials::Systems::SpatialSystem::makeDirty(registry, enemyEntity);

				// Record the head's breadcrumb trail.
				constexpr float trailSampleSpacing = 0.12f;
				auto &trail = enemy.trail;
				if (trail.empty() ||
					glm::distance2(trail.back(), headPosition) > trailSampleSpacing * trailSampleSpacing)
					trail.push_back(headPosition);
				constexpr size_t maxTrailPoints = 48;
				if (trail.size() > maxTrailPoints)
					trail.erase(trail.begin(), trail.begin() + static_cast<long long>(trail.size() - maxTrailPoints));

				// Returns the point at the given arc-length behind the head,
				// walking the trail backwards; extends past the oldest point if
				// needed.
				const auto positionOnTrail = [&](float distanceBehind) {
					float remaining = distanceBehind;
					glm::vec3 current = headPosition;
					for (size_t index = trail.size(); index-- > 0;) {
						const auto &point = trail[index];
						const float span = glm::distance(current, point);
						if (span >= remaining && span > 0.0001f)
							return current + (point - current) * (remaining / span);
						remaining -= span;
						current = point;
					}
					return current - enemy.heading * remaining;
				};

				// Body segments follow single-file along the head's own path,
				// each hugging the surface with its OWN normal so the chain can
				// straddle floor and wall.
				glm::vec3 previousPosition = headPosition;
				for (size_t segmentIndex = 1; segmentIndex < enemy.segments.size(); segmentIndex++) {
					auto segmentEntity = enemy.segments[segmentIndex];
					auto &segmentNormal = enemy.segmentNormals[segmentIndex];
					auto &segmentSpatial =
						registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(segmentEntity);
					auto segmentPosition = positionOnTrail(Systems::centipedeSegmentSpacing * static_cast<float>(segmentIndex));
					const auto segmentStick =
						physics.raycastStatic(segmentPosition + segmentNormal * 0.7f, -segmentNormal, 2.2f);
					if (segmentStick.has_value()) {
						segmentPosition = segmentStick->position + segmentNormal * 0.45f;
						segmentNormal =
							glm::normalize(glm::mix(segmentNormal, segmentStick->normal, std::min(10.0f * deltaTime, 1.0f)));
					} else {
						// Follow the leader's frame through edges.
						const auto &leaderNormal = enemy.segmentNormals[segmentIndex - 1];
						segmentNormal = glm::normalize(glm::mix(segmentNormal, leaderNormal, std::min(6.0f * deltaTime, 1.0f)));
					}
					auto towardsLeader = previousPosition - segmentPosition;
					if (glm::length2(towardsLeader) < 0.0001f)
						towardsLeader = enemy.heading;
					segmentSpatial.position = glm::vec4(segmentPosition, 1.0f);
					segmentSpatial.rotation = glm::quatLookAt(glm::normalize(towardsLeader), segmentNormal);
					Spatials::Systems::SpatialSystem::makeDirty(registry, segmentEntity);
					previousPosition = segmentPosition;
				}

				// Contact damage from any segment.
				enemy.contactCooldownLeft = std::max(0.0f, enemy.contactCooldownLeft - deltaTime);
				if (enemy.contactCooldownLeft <= 0.0f) {
					for (auto segmentEntity : enemy.segments) {
						const auto &segmentSpatial =
							registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(segmentEntity);
						if (glm::distance2(glm::vec3(segmentSpatial.position), playerPosition + glm::vec3(0.0f, 1.0f, 0.0f)) <
							1.4f * 1.4f) {
							enemySystem.damagePlayer(enemy.contactDamage);
							enemy.contactCooldownLeft = 1.0f;
							break;
						}
					}
				}

				enemy.legRig->update(registry, physics, enemy.heading * enemy.speed, deltaTime);
			});
	}
}  // namespace drk::Game::Behaviors
