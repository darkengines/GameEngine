#include "PlayerSystem.hpp"

#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>

#include <algorithm>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "../../Physics/Components/Body.hpp"
#include "../../Physics/ObjectLayerPairFilter.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/Health.hpp"

namespace drk::Game::Systems {
	namespace {
		constexpr float capsuleRadius = 0.4f;
		constexpr float capsuleHalfHeight = 0.7f;  // cylinder half height; total ~2.2 with caps
		constexpr float pitY = -60.0f;
		constexpr float projectileLifetime = 4.0f;

		struct PoolConfig {
			size_t count;
			float radius;
			glm::vec4 color;
			float mass;
			float restitution;
			float gravityFactor;
		};

		// Order matches ProjectilePoolIndex.
		constexpr std::array<PoolConfig, ProjectilePoolCount> poolConfigs{ {
			{ 48, 0.07f, { 1.0f, 0.85f, 0.2f, 1.0f }, 0.1f, 0.4f, 1.0f },   // pellets
			{ 6, 0.10f, { 0.3f, 0.9f, 1.0f, 1.0f }, 0.2f, 0.0f, 0.0f },     // sniper
			{ 6, 0.35f, { 0.35f, 0.3f, 0.3f, 1.0f }, 4.0f, 0.4f, 1.0f },    // canon
			{ 8, 0.22f, { 0.3f, 0.9f, 0.3f, 1.0f }, 0.6f, 0.45f, 1.0f },    // grenades
			{ 8, 0.18f, { 1.0f, 0.35f, 0.1f, 1.0f }, 0.5f, 0.0f, 0.1f },    // rockets
		} };

		// Quake-style acceleration: only add speed along wishDir up to wishSpeed.
		void accelerate(glm::vec3 &velocity, glm::vec3 wishDirection, float wishSpeed, float acceleration, float deltaTime) {
			const float currentSpeed = glm::dot(glm::vec3(velocity.x, 0.0f, velocity.z), wishDirection);
			const float addSpeed = wishSpeed - currentSpeed;
			if (addSpeed <= 0.0f)
				return;
			const float accelerationSpeed = std::min(acceleration * deltaTime, addSpeed);
			velocity += wishDirection * accelerationSpeed;
		}
	}  // namespace

	PlayerSystem::PlayerSystem(entt::registry &registry,
		Engine::EngineState &engineState,
		Physics::Systems::PhysicsSystem &physicsSystem,
		Prefabs::PrefabFactory &prefabFactory)
		: registry(registry), engineState(engineState), physicsSystem(physicsSystem), prefabFactory(prefabFactory) {}

	float PlayerSystem::randomSymmetric() {
		return std::uniform_real_distribution<float>(-1.0f, 1.0f)(randomEngine);
	}

	entt::entity PlayerSystem::createPlayer(glm::vec3 position) {
		playerEntity = registry.create();
		registry.emplace<Components::Player>(playerEntity);
		registry.emplace<Components::Health>(playerEntity);

		JPH::CharacterVirtualSettings settings;
		settings.mShape = JPH::RotatedTranslatedShapeSettings(
			JPH::Vec3(0, capsuleHalfHeight + capsuleRadius, 0),
			JPH::Quat::sIdentity(),
			new JPH::CapsuleShape(capsuleHalfHeight, capsuleRadius))
			.Create()
			.Get();
		settings.mMaxSlopeAngle = glm::radians(50.0f);
		settings.mCharacterPadding = 0.02f;

		character = new JPH::CharacterVirtual(&settings,
			JPH::Vec3(position.x, position.y, position.z),
			JPH::Quat::sIdentity(),
			0,
			&physicsSystem.getJoltPhysicsSystem());
		previousCharacterPosition = currentCharacterPosition = position;

		initializeProjectilePools();
		return playerEntity;
	}

	void PlayerSystem::initializeProjectilePools() {
		// Closed pit the pooled projectiles rest (and fall asleep) in.
		auto pitEntity = prefabFactory.createBoxVisual({ 0.0f, pitY - 1.0f, 0.0f },
			glm::identity<glm::quat>(),
			{ 10.0f, 1.0f, 10.0f },
			{ 0.1f, 0.1f, 0.1f, 1.0f });
		Physics::Components::Body pitBody{ .motionType = JPH::EMotionType::Static,
			.mass = 0.0f,
			.collisionLayer = Physics::Layers::NON_MOVING };
		JPH::BoxShapeSettings pitShapeSettings(JPH::Vec3(5.0f, 0.5f, 5.0f));
		pitShapeSettings.SetEmbedded();
		pitBody.shape = pitShapeSettings.Create().Get();
		registry.emplace<Physics::Components::Body>(pitEntity, pitBody);

		pools.resize(ProjectilePoolCount);
		size_t globalIndex = 0;
		for (size_t poolIndex = 0; poolIndex < ProjectilePoolCount; poolIndex++) {
			const auto &config = poolConfigs[poolIndex];
			auto &pool = pools[poolIndex];
			pool.radius = config.radius;
			pool.slots.reserve(config.count);
			for (size_t slotIndex = 0; slotIndex < config.count; slotIndex++, globalIndex++) {
				const glm::vec3 restPosition(static_cast<float>(globalIndex % 10) * 0.6f - 2.7f,
					pitY + 1.0f,
					static_cast<float>(globalIndex / 10) * 0.55f - 2.4f);
				auto projectileEntity =
					prefabFactory.createSphereVisual(restPosition, glm::vec3(config.radius), config.color);

				Physics::Components::Body body{ .motionType = JPH::EMotionType::Dynamic,
					.mass = config.mass,
					.collisionLayer = Physics::Layers::MOVING,
					.restitution = config.restitution,
					.motionQuality = JPH::EMotionQuality::LinearCast,
					.gravityFactor = config.gravityFactor };
				JPH::SphereShapeSettings shapeSettings(config.radius);
				shapeSettings.SetEmbedded();
				body.shape = shapeSettings.Create().Get();
				registry.emplace<Physics::Components::Body>(projectileEntity, body);

				ProjectileSlot slot;
				slot.entity = projectileEntity;
				slot.restPosition = restPosition;
				pool.slots.push_back(slot);
			}
		}
	}

	const char *PlayerSystem::getWeaponName() const {
		if (playerEntity == entt::null)
			return "";
		const auto &player = registry.get<Components::Player>(playerEntity);
		return weaponDefs[player.currentWeapon].name;
	}

	void PlayerSystem::parkProjectile(ProjectileSlot &slot) {
		slot.active = false;
		slot.age = 0.0f;
		slot.explodeRequested = false;
		slot.lastHitEnemy = entt::null;
		if (!registry.all_of<JPH::BodyID>(slot.entity))
			return;
		const auto &bodyID = registry.get<JPH::BodyID>(slot.entity);
		auto &bodyInterface = physicsSystem.getJoltPhysicsSystem().GetBodyInterface();
		bodyInterface.SetLinearVelocity(bodyID, JPH::Vec3::sZero());
		bodyInterface.SetAngularVelocity(bodyID, JPH::Vec3::sZero());
		bodyInterface.SetPositionAndRotation(bodyID,
			JPH::Vec3(slot.restPosition.x, slot.restPosition.y, slot.restPosition.z),
			JPH::Quat::sIdentity(),
			JPH::EActivation::DontActivate);
	}

	void PlayerSystem::fireOne(ProjectilePool &pool, const WeaponDef &weapon, glm::vec3 position, glm::vec3 velocity) {
		auto &slot = pool.slots[pool.next % pool.slots.size()];
		pool.next++;

		// The Jolt body is created by addBodies on the frame after pool setup;
		// until then (or if creation failed) simply skip the shot.
		if (!registry.all_of<JPH::BodyID>(slot.entity))
			return;

		slot.active = true;
		slot.age = 0.0f;
		slot.damage = weapon.damage;
		slot.pierceLeft = weapon.pierceCount;
		slot.pierceFalloff = weapon.pierceFalloff;
		slot.lastHitEnemy = entt::null;
		slot.explosionRadius = weapon.explosionRadius;
		slot.explosionDamage = weapon.explosionDamage;
		slot.hasFuse = weapon.fuseTime > 0.0f;
		slot.fuseLeft = weapon.fuseTime;
		slot.submunitions = weapon.submunitions;
		slot.explodeOnStop = weapon.explodeOnStop;
		slot.firedSpeed = glm::length(velocity);
		slot.explodeRequested = false;
		slot.previousPosition = position;

		const auto &bodyID = registry.get<JPH::BodyID>(slot.entity);
		auto &bodyInterface = physicsSystem.getJoltPhysicsSystem().GetBodyInterface();
		bodyInterface.SetPositionAndRotation(bodyID,
			JPH::Vec3(position.x, position.y, position.z),
			JPH::Quat::sIdentity(),
			JPH::EActivation::Activate);
		bodyInterface.SetLinearVelocity(bodyID, JPH::Vec3(velocity.x, velocity.y, velocity.z));
		bodyInterface.SetAngularVelocity(bodyID, JPH::Vec3::sZero());
	}

	void PlayerSystem::fire(Components::Player &player) {
		const auto &weapon = weaponDefs[player.currentWeapon];
		auto &pool = pools[weapon.poolIndex];

		const auto orientation = glm::quat(glm::vec3(player.pitch, player.yaw, 0.0f));
		const auto forward = orientation * glm::vec3(0.0f, 0.0f, -1.0f);
		const auto right = orientation * glm::vec3(1.0f, 0.0f, 0.0f);
		const auto up = orientation * glm::vec3(0.0f, 1.0f, 0.0f);
		const auto characterPosition = character->GetPosition();
		const auto muzzle = glm::vec3(characterPosition.GetX(),
			characterPosition.GetY() + player.eyeHeight,
			characterPosition.GetZ()) +
			forward * 1.0f;

		for (int pellet = 0; pellet < weapon.pellets; pellet++) {
			auto direction = forward;
			if (weapon.spread > 0.0f) {
				direction = glm::normalize(
					forward + right * (randomSymmetric() * weapon.spread) + up * (randomSymmetric() * weapon.spread));
			}
			fireOne(pool, weapon, muzzle, direction * weapon.speed + player.velocity);
		}
	}

	void PlayerSystem::spawnSubmunitions(glm::vec3 origin, int count) {
		auto &pool = pools[PelletPool];
		const WeaponDef submunition{ "Submunition", 0.0f, 1, 0.0f, 12.0f, 12.0f, 0, 0.5f, 0.0f, 0.0f, 0.0f, 0, false,
			PelletPool };
		for (int index = 0; index < count; index++) {
			const auto direction = glm::normalize(
				glm::vec3(randomSymmetric(), 1.2f + std::abs(randomSymmetric()) * 0.5f, randomSymmetric()));
			fireOne(pool, submunition, origin + glm::vec3(0.0f, 0.3f, 0.0f), direction * submunition.speed);
		}
	}

	void PlayerSystem::updateProjectiles(float deltaTime) {
		auto &bodyInterface = physicsSystem.getJoltPhysicsSystem().GetBodyInterface();
		for (auto &pool : pools) {
			for (auto &slot : pool.slots) {
				if (!slot.active)
					continue;
				slot.age += deltaTime;

				if (slot.hasFuse) {
					slot.fuseLeft -= deltaTime;
					if (slot.fuseLeft <= 0.0f)
						slot.explodeRequested = true;
				}

				if (slot.explodeOnStop && slot.age > 0.1f && registry.all_of<JPH::BodyID>(slot.entity)) {
					const auto &bodyID = registry.get<JPH::BodyID>(slot.entity);
					const auto speed = bodyInterface.GetLinearVelocity(bodyID).Length();
					if (speed < slot.firedSpeed * 0.5f)
						slot.explodeRequested = true;
				}

				// Fuseless projectiles simply expire; fused/impact ones detonate
				// via explodeRequested handled by the enemy system.
				if (!slot.hasFuse && !slot.explodeOnStop && slot.age > projectileLifetime)
					parkProjectile(slot);
				else if (slot.explodeOnStop && slot.age > projectileLifetime)
					slot.explodeRequested = true;
			}
		}
	}

	void PlayerSystem::handleLook(const Controllers::InputSnapshot &input) {
		if (playerEntity == entt::null)
			return;
		auto &player = registry.get<Components::Player>(playerEntity);
		player.yaw -= input.lookDelta.x * player.mouseSensitivity;
		player.pitch -= input.lookDelta.y * player.mouseSensitivity;
		player.pitch = std::clamp(player.pitch, -glm::half_pi<float>() + 0.01f, glm::half_pi<float>() - 0.01f);
	}

	void PlayerSystem::fixedUpdate(const Controllers::InputSnapshot &input, float deltaTime) {
		if (playerEntity == entt::null)
			return;
		auto &player = registry.get<Components::Player>(playerEntity);
		previousCharacterPosition = currentCharacterPosition;

		if (input.weaponSelect >= 0 && input.weaponSelect < static_cast<int>(weaponDefs.size()))
			player.currentWeapon = input.weaponSelect;

		player.dashCooldownLeft = std::max(0.0f, player.dashCooldownLeft - deltaTime);
		player.fireCooldownLeft = std::max(0.0f, player.fireCooldownLeft - deltaTime);

		updateProjectiles(deltaTime);

		if ((input.firePressed || input.firing) && player.fireCooldownLeft <= 0.0f) {
			fire(player);
			player.fireCooldownLeft = weaponDefs[player.currentWeapon].cooldown;
		}

		const auto yawRotation = glm::angleAxis(player.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
		glm::vec3 wishDirection(0.0f);
		if (input.moveAxis != glm::vec2(0.0f)) {
			wishDirection = yawRotation * glm::normalize(glm::vec3(input.moveAxis.x, 0.0f, -input.moveAxis.y));
		}

		auto &velocity = player.velocity;
		const bool onGround = character->GetGroundState() == JPH::CharacterVirtual::EGroundState::OnGround;
		player.onGround = onGround;

		// Dash: horizontal velocity burst that overrides steering for its duration.
		if (input.dashPressed && player.dashCooldownLeft <= 0.0f && player.dashTimeLeft <= 0.0f) {
			player.dashDirection = wishDirection != glm::vec3(0.0f)
				? wishDirection
				: yawRotation * glm::vec3(0.0f, 0.0f, -1.0f);
			player.dashTimeLeft = player.dashDuration;
			player.dashCooldownLeft = player.dashCooldown;
		}

		if (player.dashTimeLeft > 0.0f) {
			player.dashTimeLeft -= deltaTime;
			velocity.x = player.dashDirection.x * player.dashSpeed;
			velocity.z = player.dashDirection.z * player.dashSpeed;
			velocity.y = 0.0f;
		} else {
			if (onGround) {
				// Ground friction.
				glm::vec3 horizontal(velocity.x, 0.0f, velocity.z);
				const float speed = glm::length(horizontal);
				if (speed > 0.0f) {
					const float drop = speed * player.friction * deltaTime;
					horizontal *= std::max(speed - drop, 0.0f) / speed;
					velocity.x = horizontal.x;
					velocity.z = horizontal.z;
				}
				accelerate(velocity, wishDirection, player.groundSpeed, player.groundAcceleration, deltaTime);
				velocity.y = -0.5f;
				if (input.jumpPressed)
					velocity.y = player.jumpSpeed;
			} else {
				accelerate(velocity, wishDirection, player.groundSpeed, player.airAcceleration, deltaTime);
				velocity.y -= player.gravity * deltaTime;
			}
		}

		character->SetLinearVelocity(JPH::Vec3(velocity.x, velocity.y, velocity.z));

		JPH::CharacterVirtual::ExtendedUpdateSettings updateSettings;
		auto &joltSystem = physicsSystem.getJoltPhysicsSystem();
		character->ExtendedUpdate(deltaTime,
			JPH::Vec3(0.0f, -player.gravity, 0.0f),
			updateSettings,
			joltSystem.GetDefaultBroadPhaseLayerFilter(Physics::Layers::MOVING),
			joltSystem.GetDefaultLayerFilter(Physics::Layers::MOVING),
			{},
			{},
			physicsSystem.getTempAllocator());

		const auto resultVelocity = character->GetLinearVelocity();
		velocity = glm::vec3(resultVelocity.GetX(), resultVelocity.GetY(), resultVelocity.GetZ());

		const auto resultPosition = character->GetPosition();
		currentCharacterPosition = { resultPosition.GetX(), resultPosition.GetY(), resultPosition.GetZ() };
	}

	void PlayerSystem::syncCamera(float interpolationAlpha) {
		if (playerEntity == entt::null || engineState.cameraEntity == entt::null)
			return;
		const auto &player = registry.get<Components::Player>(playerEntity);
		const auto eyePosition = glm::mix(previousCharacterPosition,
			currentCharacterPosition,
			std::clamp(interpolationAlpha, 0.0f, 1.0f));

		auto &cameraSpatial = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(
			engineState.cameraEntity);
		cameraSpatial.position = glm::vec4(eyePosition.x, eyePosition.y + player.eyeHeight, eyePosition.z, 1.0f);
		cameraSpatial.rotation = glm::quat(glm::vec3(player.pitch, player.yaw, 0.0f));
		Spatials::Systems::SpatialSystem::makeDirty(registry, engineState.cameraEntity);
	}

	glm::vec3 PlayerSystem::getPosition() const {
		const auto position = character->GetPosition();
		return { position.GetX(), position.GetY(), position.GetZ() };
	}

	void PlayerSystem::resetPlayer(glm::vec3 position) {
		character->SetPosition(JPH::Vec3(position.x, position.y, position.z));
		character->SetLinearVelocity(JPH::Vec3::sZero());
		previousCharacterPosition = currentCharacterPosition = position;
		auto &player = registry.get<Components::Player>(playerEntity);
		player.velocity = glm::vec3(0.0f);
		player.dashTimeLeft = 0.0f;
		player.dashCooldownLeft = 0.0f;
		auto &health = registry.get<Components::Health>(playerEntity);
		health.current = health.max;
		for (auto &pool : pools) {
			for (auto &slot : pool.slots) {
				if (slot.active)
					parkProjectile(slot);
			}
		}
	}
}  // namespace drk::Game::Systems
