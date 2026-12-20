#include "EnemySystem.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/norm.hpp>
#include <glm/gtx/quaternion.hpp>
#include <limits>

#include "../../Assets/Components/ExtremityCollection.hpp"
#include "../../Graphics/SynchronizationState.hpp"
#include "../../Materials/Components/Material.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Materials/Models/Material.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/Health.hpp"
#include "EnemyDefs.hpp"
#include "EnemyMath.hpp"
#include "../../Game/Systems/LegRig.hpp"
#include "../../Game/Systems/SkeletalLegRig.hpp"

namespace drk::Game::Systems {
	namespace {
		constexpr glm::vec3 parkPosition{ 40.0f, -80.0f, 40.0f };
		constexpr glm::vec4 rusherColor{ 0.85f, 0.1f, 0.1f, 1.0f };
		constexpr glm::vec4 shooterColor{ 0.95f, 0.5f, 0.1f, 1.0f };
		constexpr glm::vec4 walkerColor{ 0.25f, 0.35f, 0.8f, 1.0f };
		constexpr glm::vec4 centipedeColor{ 0.6f, 0.2f, 0.75f, 1.0f };
		constexpr glm::vec4 legColor{ 0.15f, 0.15f, 0.18f, 1.0f };
		constexpr glm::vec4 flashColor{ 1.0f, 1.0f, 1.0f, 1.0f };
		constexpr glm::vec4 enemyProjectileColor{ 1.0f, 0.25f, 0.1f, 1.0f };

		// Walker visual: a native asset (armature + walk-forward animation),
		// exported once via `drk --export-asset d:/models/ar.glb
		// assets/models/walker` (committed to the repo) instead of the
		// procedural box+IK-leg rig the other pooled enemies still use. The
		// exported source (ar.glb over the sibling ar.fbx) was chosen because
		// the FBX shipped with no texture files alongside it (d:/models/ had
		// only the .fbx, nothing for the loader's texture resolution to
		// find); ar.glb likely embeds its textures instead.
		// Measured directly (summed the loaded mesh AABBs pre-scale): the raw
		// model is ~438 units tall on Y, so this scale lands it at ~1.75m -
		// the exporter's declared unit clearly wasn't meters despite glTF's
		// spec default. Yaw is still a guess; retune it if the model faces
		// sideways.
		// Path is relative to the executable's working directory, which by
		// convention (see AGENTS.md) is the build directory, not the repo
		// root - matches the skybox's own "../../../assets/..." path for the
		// same reason (out/build/<preset>/ -> out/ -> repo root, 3 levels up).
		constexpr const char *walkerAssetPath = "../../../assets/arachnotron";
		constexpr float walkerModelScale = 0.004f;
	}  // namespace

	EnemySystem::EnemySystem(entt::registry &registry,
		Engine::EngineState &engineState,
		Prefabs::PrefabFactory &prefabFactory,
		PlayerSystem &playerSystem,
		Assets::AssetManager &assetManager)
		: registry(registry)
		, engineState(engineState)
		, prefabFactory(prefabFactory)
		, playerSystem(playerSystem)
		, assetManager(assetManager) {}

	void EnemySystem::createWalker() {
		// AssetManager caches the walker's mesh/material/texture/skeleton
		// definition by path, so the walkerPoolSize instances created here
		// share one set of GPU uploads instead of each re-parsing the source
		// file independently (the old AssimpLoader-per-pool-slot approach).
		// Trade-off: because materials are shared across instances, a
		// hit-flash (see takeDamage/setEnemyMaterialColor) will visibly tint
		// every active Walker at once rather than just the one hit - the
		// engine has no per-instance material override, only per-instance
		// mesh+material duplication (see createUniqueBoxVisual/
		// createUniqueSphereVisual), which would give up the GPU sharing this
		// migration is for. Acceptable for a small, blocky-in-mind pool of 4.
		// includeAnimations=false: this model walks via SkeletalLegRig's
		// procedural IK instead of its baked walk_forward clip - mixing both
		// would have whichever runs last each frame clobber the other (see
		// AssetManager::instantiate's own note).
		auto rootEntity = assetManager.instantiate(
			walkerAssetPath, parkPosition, glm::identity<glm::quat>(), glm::vec3(walkerModelScale), false);

		auto &enemy = registry.emplace<Components::Enemy>(rootEntity);
		enemy.type = Components::EnemyType::Walker;
		if (const auto *definition = assetManager.findLoadedModel(walkerAssetPath)) {
			for (auto meshEntity : definition->meshEntities) {
				if (const auto *materialReference = registry.try_get<Materials::Components::MaterialReference>(meshEntity);
					materialReference && materialReference->materialEntity != entt::null)
					enemy.materialEntities.push_back(materialReference->materialEntity);
			}
		}
		enemy.baseColor = walkerColor;
		enemy.scoreValue = 250;
		enemy.hitRadius = 0.8f;
		enemy.segments = { rootEntity };
		// Only the root goes in `parts`: parking moves it to the pit and the
		// rest of the loaded hierarchy (mesh/bones) follows via scene-graph
		// propagation, same as any other parented node.
		enemy.parts = { rootEntity };
		enemy.strafePhase = static_cast<float>(enemies.size()) * 0.9f;

		// Procedural leg rig, resolved off this instance's ExtremityCollection
		// (built by instantiate() from the arachnotron.import.json-tagged
		// bones - see AssetManager::instantiate/Assets::Components::
		// ExtremityCollection). No collection (or an untagged model) means no
		// legs get driven - the loaded mesh just stands still on its root's
		// own ground-follow instead.
		if (const auto *extremityCollection = registry.try_get<Assets::Components::ExtremityCollection>(rootEntity)) {
			enemy.skeletalLegRig =
				std::make_unique<SkeletalLegRig>(SkeletalLegRig::create(registry, extremityCollection->extremityBoneEntities));
			enemy.skeletalLegRig->plantAll(registry, playerSystem.getPhysics());
		}
		enemies.push_back(rootEntity);
	}

	void EnemySystem::createCentipede() {
		std::array<Prefabs::PrefabFactory::UniqueVisual, 3> segmentVisuals;
		const std::array<float, 3> segmentSizes{ 0.75f, 0.7f, 0.62f };
		for (size_t index = 0; index < segmentVisuals.size(); index++) {
			const auto shade = centipedeColor * (1.0f - 0.12f * static_cast<float>(index));
			segmentVisuals[index] = prefabFactory.createUniqueBoxVisual(
				parkPosition, glm::vec3(segmentSizes[index]), { shade.r, shade.g, shade.b, 1.0f });
		}

		auto headEntity = segmentVisuals[0].nodeEntity;
		auto &enemy = registry.emplace<Components::Enemy>(headEntity);
		enemy.type = Components::EnemyType::Centipede;
		enemy.baseColor = centipedeColor;
		enemy.scoreValue = 500;
		enemy.hitRadius = 0.75f;
		enemy.strafePhase = static_cast<float>(enemies.size()) * 1.1f;
		for (const auto &visual : segmentVisuals) {
			enemy.materialEntities.push_back(visual.materialEntity);
			enemy.segments.push_back(visual.nodeEntity);
			enemy.parts.push_back(visual.nodeEntity);
		}

		enemy.legRig = std::make_unique<LegRig>();
		enemy.legRig->upperLength = 0.6f;
		enemy.legRig->lowerLength = 0.6f;
		enemy.legRig->outReach = 0.42f;
		enemy.legRig->stepThreshold = 0.38f;
		enemy.legRig->stepDuration = 0.1f;
		for (size_t segmentIndex = 0; segmentIndex < enemy.segments.size(); segmentIndex++) {
			for (int side = -1; side <= 1; side += 2) {
				const glm::vec3 hipOffset(0.3f * static_cast<float>(side), -0.1f, 0.0f);
				const auto outDirection = glm::vec3(static_cast<float>(side), 0.0f, 0.0f);
				auto leg = LegRig::createLeg(prefabFactory,
					enemy.segments[segmentIndex],
					hipOffset,
					outDirection,
					static_cast<int>(segmentIndex + (side > 0 ? 1 : 0)) % 2,
					parkPosition,
					0.06f,
					legColor);
				enemy.parts.push_back(leg.upperEntity);
				enemy.parts.push_back(leg.lowerEntity);
				enemy.parts.push_back(leg.footEntity);
				enemy.legRig->legs.push_back(leg);
			}
		}
		enemies.push_back(headEntity);
	}

	void EnemySystem::initialize() {
		enemies.reserve(rusherPoolSize + shooterPoolSize + walkerPoolSize + centipedePoolSize);
		for (size_t index = 0; index < rusherPoolSize; index++) {
			auto visual = prefabFactory.createUniqueSphereVisual(parkPosition, glm::vec3(0.6f), rusherColor);
			auto &enemy = registry.emplace<Components::Enemy>(visual.nodeEntity);
			enemy.type = Components::EnemyType::Rusher;
			enemy.materialEntities = { visual.materialEntity };
			enemy.baseColor = rusherColor;
			enemy.scoreValue = 100;
			enemy.hitRadius = 0.7f;
			enemy.segments = { visual.nodeEntity };
			enemy.parts = { visual.nodeEntity };
			enemy.strafePhase = static_cast<float>(index) * 0.7f;
			enemies.push_back(visual.nodeEntity);
		}
		for (size_t index = 0; index < shooterPoolSize; index++) {
			auto visual = prefabFactory.createUniqueBoxVisual(parkPosition, glm::vec3(0.9f), shooterColor);
			auto &enemy = registry.emplace<Components::Enemy>(visual.nodeEntity);
			enemy.type = Components::EnemyType::Shooter;
			enemy.materialEntities = { visual.materialEntity };
			enemy.baseColor = shooterColor;
			enemy.scoreValue = 150;
			enemy.hitRadius = 0.85f;
			enemy.segments = { visual.nodeEntity };
			enemy.parts = { visual.nodeEntity };
			enemy.strafePhase = static_cast<float>(index) * 1.3f;
			enemies.push_back(visual.nodeEntity);
		}
		for (size_t index = 0; index < walkerPoolSize; index++)
			createWalker();
		for (size_t index = 0; index < centipedePoolSize; index++)
			createCentipede();

		enemyProjectiles.resize(enemyProjectilePoolSize);
		for (auto &slot : enemyProjectiles) {
			slot.entity = prefabFactory.createSphereVisual(parkPosition, glm::vec3(0.18f), enemyProjectileColor);
		}
	}

	bool EnemySystem::spawn(Components::EnemyType type, glm::vec3 position, float difficultyScale) {
		for (auto enemyEntity : enemies) {
			auto &enemy = registry.get<Components::Enemy>(enemyEntity);
			if (enemy.active || enemy.type != type)
				continue;
			enemy.active = true;
			enemy.flashTimeLeft = 0.0f;
			enemy.contactCooldownLeft = 0.0f;

			const auto &def = enemyDefs[static_cast<size_t>(type)];
			enemy.maxHp = def.baseMaxHp * difficultyScale;
			enemy.speed = def.speedScalesWithDifficulty ? std::min(def.speed * difficultyScale, def.speedCap) : def.speed;
			enemy.contactDamage = def.contactDamage;
			if (def.fireCooldownBase > 0.0f)
				enemy.fireCooldownLeft = def.fireCooldownBase + enemy.strafePhase * 0.2f;
			if (type == Components::EnemyType::Centipede) {
				enemy.surfaceNormal = { 0.0f, 1.0f, 0.0f };
				enemy.segmentNormals.assign(enemy.segments.size(), { 0.0f, 1.0f, 0.0f });
			}

			enemy.hp = enemy.maxHp;
			enemy.bestPlayerDistance = 1000000.0f;
			enemy.progressTimer = 0.0f;
			enemy.detourTimeLeft = 0.0f;
			enemy.detourCount = 0;
			enemy.floorRecoveryLeft = 0.0f;
			setEnemyMaterialColor(enemy, enemy.baseColor);
			moveEnemy(enemyEntity, position);

			if (enemy.type == Components::EnemyType::Centipede) {
				enemy.heading = glm::normalize(glm::vec3(-position.x, 0.0f, -position.z) + glm::vec3(0.01f));
				// Seed the trail with a straight line behind the head.
				enemy.trail.clear();
				for (int point = 25; point >= 1; point--)
					enemy.trail.push_back(position - enemy.heading * 0.12f * static_cast<float>(point));
				for (size_t segmentIndex = 1; segmentIndex < enemy.segments.size(); segmentIndex++) {
					moveEnemy(enemy.segments[segmentIndex],
						position - enemy.heading * centipedeSegmentSpacing * static_cast<float>(segmentIndex));
				}
			}
			if (enemy.legRig)
				enemy.legRig->plantAll(registry, playerSystem.getPhysics());
			if (enemy.skeletalLegRig)
				enemy.skeletalLegRig->plantAll(registry, playerSystem.getPhysics());
			return true;
		}
		return false;
	}

	void EnemySystem::moveEnemy(entt::entity enemyEntity, glm::vec3 targetPosition) {
		auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(enemyEntity);
		spatial.position = glm::vec4(targetPosition, 1.0f);
		Spatials::Systems::SpatialSystem::makeDirty(registry, enemyEntity);
	}

	void EnemySystem::update(float deltaTime) {
		// Per-type movement/AI has already run this substep (the
		// Rusher/Shooter/Walker/Centipede behavior systems, called before this
		// from Game::run()); this handles what's common to every enemy
		// regardless of type: hit-flash decay, and projectiles fired by
		// shooters flying/colliding this frame.
		for (auto enemyEntity : enemies) {
			auto &enemy = registry.get<Components::Enemy>(enemyEntity);
			if (!enemy.active)
				continue;
			if (enemy.flashTimeLeft > 0.0f) {
				enemy.flashTimeLeft -= deltaTime;
				if (enemy.flashTimeLeft <= 0.0f)
					setEnemyMaterialColor(enemy, enemy.baseColor);
			}
		}
		updateEnemyProjectiles(playerSystem.getPosition(), deltaTime);
		checkPlayerProjectileHits();
	}

	glm::vec3 EnemySystem::applyGroundedMovement(glm::vec3 position, glm::vec3 moveDelta, float hover, float deltaTime) const {
		auto &physics = playerSystem.getPhysics();

		// Move horizontally, sliding along static geometry instead of passing
		// through it.
		if (glm::length2(moveDelta) > 0.000001f) {
			auto moveDirection = glm::normalize(moveDelta);
			const float moveLength = glm::length(moveDelta);
			const auto hit = physics.raycastStatic(position + glm::vec3(0.0f, 0.4f, 0.0f), moveDirection, moveLength + 0.5f);
			if (hit.has_value() && hit->distance < moveLength + 0.45f) {
				auto wallNormal = hit->normal;
				wallNormal.y = 0.0f;
				if (glm::length2(wallNormal) > 0.001f) {
					wallNormal = glm::normalize(wallNormal);
					moveDelta -= wallNormal * glm::dot(moveDelta, wallNormal);
				} else {
					moveDelta = glm::vec3(0.0f);
				}
			}
			position += moveDelta;
		}

		// Follow the terrain height (ramps, stairs, raised floors). The step
		// cap keeps grounded enemies from adopting obstacle tops as floor -
		// only the centipede may climb walls.
		constexpr float maxStepUp = 0.55f;
		const float supportedHeight = position.y - hover;
		// Cast from just above the highest walkable step (relative to the feet)
		// so taller obstacle tops are simply not visible to the ray.
		const auto ground =
			physics.raycastStatic(position + glm::vec3(0.0f, maxStepUp + 0.1f - hover, 0.0f), { 0.0f, -1.0f, 0.0f }, 6.0f);
		float groundHeight = supportedHeight;
		if (ground.has_value() && ground->position.y <= supportedHeight + maxStepUp)
			groundHeight = ground->position.y;
		position.y = glm::mix(position.y, groundHeight + hover, std::min(10.0f * deltaTime, 1.0f));

		// Keep enemies out of registered obstacle discs and inside the arena.
		for (const auto &obstacle : obstacles) {
			glm::vec2 delta(position.x - obstacle.x, position.z - obstacle.y);
			const float minDistance = obstacle.w + 0.8f;
			const float deltaLength2 = glm::length2(delta);
			if (deltaLength2 > 0.0001f && deltaLength2 < minDistance * minDistance) {
				const auto pushed = glm::normalize(delta) * minDistance;
				position.x = obstacle.x + pushed.x;
				position.z = obstacle.y + pushed.y;
			}
		}
		position.x = std::clamp(position.x, -arenaBound, arenaBound);
		position.z = std::clamp(position.z, -arenaBound, arenaBound);
		return position;
	}

	void EnemySystem::fireEnemyProjectile(glm::vec3 from, glm::vec3 towards) {
		for (auto &slot : enemyProjectiles) {
			if (slot.active)
				continue;
			slot.active = true;
			slot.age = 0.0f;
			slot.velocity = glm::normalize(towards - from) * 10.0f;
			auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(slot.entity);
			spatial.position = glm::vec4(from, 1.0f);
			Spatials::Systems::SpatialSystem::makeDirty(registry, slot.entity);
			return;
		}
	}

	void EnemySystem::updateEnemyProjectiles(glm::vec3 playerPosition, float deltaTime) {
		auto &physics = playerSystem.getPhysics();
		const auto playerCenter = playerPosition + glm::vec3(0.0f, 1.1f, 0.0f);
		for (auto &slot : enemyProjectiles) {
			if (!slot.active)
				continue;
			slot.age += deltaTime;
			auto &spatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(slot.entity);
			glm::vec3 position(spatial.position);
			const float stepLength = glm::length(slot.velocity) * deltaTime;

			bool park = false;
			// Impact with static geometry along the step.
			const auto wallHit = physics.raycastStatic(position, glm::normalize(slot.velocity), stepLength + 0.2f);
			if (wallHit.has_value() && wallHit->distance <= stepLength + 0.18f)
				park = true;
			position += slot.velocity * deltaTime;

			if (!park && glm::distance2(position, playerCenter) < 0.9f * 0.9f) {
				damagePlayer(10.0f);
				park = true;
			} else if (slot.age > 4.0f || std::abs(position.x) > 60.0f || std::abs(position.z) > 60.0f) {
				park = true;
			}

			spatial.position = glm::vec4(park ? parkPosition : position, 1.0f);
			if (park) {
				slot.active = false;
			}
			Spatials::Systems::SpatialSystem::makeDirty(registry, slot.entity);
		}
	}

	void EnemySystem::explode(glm::vec3 position, ProjectileSlot &slot) {
		for (auto enemyEntity : enemies) {
			auto &enemy = registry.get<Components::Enemy>(enemyEntity);
			if (!enemy.active)
				continue;
			float nearest = std::numeric_limits<float>::max();
			for (auto segmentEntity : enemy.segments) {
				const auto &segmentSpatial =
					registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(segmentEntity);
				nearest = std::min(nearest, glm::distance(glm::vec3(segmentSpatial.position), position));
			}
			if (nearest < slot.explosionRadius) {
				// Linear falloff down to half damage at the blast edge.
				const float falloff = 1.0f - 0.5f * nearest / slot.explosionRadius;
				takeDamage(enemyEntity, enemy, slot.explosionDamage * falloff);
			}
		}
		if (slot.submunitions > 0)
			playerSystem.spawnSubmunitions(position, slot.submunitions);
	}

	void EnemySystem::checkPlayerProjectileHits() {
		auto &bodyInterface = playerSystem.getPhysics().getJoltPhysicsSystem().GetBodyInterface();
		for (auto &pool : playerSystem.getPools()) {
			for (auto &slot : pool.slots) {
				if (!slot.active)
					continue;
				if (!registry.all_of<JPH::BodyID>(slot.entity))
					continue;
				const auto joltPosition = bodyInterface.GetPosition(registry.get<JPH::BodyID>(slot.entity));
				const glm::vec3 position(joltPosition.GetX(), joltPosition.GetY(), joltPosition.GetZ());

				if (slot.explodeRequested) {
					explode(position, slot);
					playerSystem.parkProjectile(slot);
					continue;
				}
				if (slot.age < 0.02f) {
					slot.previousPosition = position;
					continue;
				}

				for (auto enemyEntity : enemies) {
					auto &enemy = registry.get<Components::Enemy>(enemyEntity);
					if (!enemy.active || enemyEntity == slot.lastHitEnemy)
						continue;
					const float hitRadius = enemy.hitRadius + pool.radius;
					bool hit = false;
					for (auto segmentEntity : enemy.segments) {
						const auto &segmentSpatial =
							registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(segmentEntity);
						if (distance2ToSegment(glm::vec3(segmentSpatial.position), slot.previousPosition, position) <
							hitRadius * hitRadius) {
							hit = true;
							break;
						}
					}
					if (!hit)
						continue;

					if (slot.explosionRadius > 0.0f) {
						explode(position, slot);
						playerSystem.parkProjectile(slot);
						break;
					}
					takeDamage(enemyEntity, enemy, slot.damage);
					if (slot.pierceLeft > 0) {
						// Piercing round: keep flying, damage decays.
						slot.pierceLeft--;
						slot.damage *= slot.pierceFalloff;
						slot.lastHitEnemy = enemyEntity;
						continue;
					}
					playerSystem.parkProjectile(slot);
					break;
				}

				if (slot.active)
					slot.previousPosition = position;
			}
		}
	}

	void EnemySystem::takeDamage(entt::entity enemyEntity, Components::Enemy &enemy, float damage) {
		enemy.hp -= damage;
		enemy.flashTimeLeft = 0.12f;
		setEnemyMaterialColor(enemy, flashColor);
		if (enemy.hp <= 0.0f) {
			score += enemy.scoreValue;
			park(enemyEntity, enemy);
		}
	}

	void EnemySystem::park(entt::entity enemyEntity, Components::Enemy &enemy) {
		enemy.active = false;
		for (auto partEntity : enemy.parts)
			moveEnemy(partEntity, parkPosition);
	}

	void EnemySystem::parkAll() {
		for (auto enemyEntity : enemies) {
			auto &enemy = registry.get<Components::Enemy>(enemyEntity);
			if (enemy.active)
				park(enemyEntity, enemy);
		}
		for (auto &slot : enemyProjectiles) {
			if (!slot.active)
				continue;
			slot.active = false;
			moveEnemy(slot.entity, parkPosition);
		}
	}

	int EnemySystem::activeCount() const {
		int count = 0;
		for (auto enemyEntity : enemies) {
			if (registry.get<Components::Enemy>(enemyEntity).active)
				count++;
		}
		return count;
	}

	void EnemySystem::setEnemyMaterialColor(const Components::Enemy &enemy, glm::vec4 color) {
		for (auto materialEntity : enemy.materialEntities) {
			auto &material = registry.get<Materials::Components::Material>(materialEntity);
			material.baseColor = color;
			material.diffuseColor = color;
			material.ambientColor = color * 0.4f;
			registry.emplace_or_replace<Graphics::SynchronizationState<Materials::Models::Material>>(
				materialEntity, engineState.getFrameCount());
		}
	}

	void EnemySystem::damagePlayer(float damage) {
		auto &health = registry.get<Components::Health>(playerSystem.getPlayerEntity());
		health.current = std::max(0.0f, health.current - damage);
	}
}  // namespace drk::Game::Systems
