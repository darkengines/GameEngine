#include "RunnerSystem.hpp"

#include <algorithm>
#include <fmt/format.h>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include "../../Cameras/Components/Camera.hpp"
#include "../../Common/Components/Dirty.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/Player.hpp"
#include "../../Game/Components/PrefabKeys.hpp"

namespace drk::Game::Systems {
	namespace {
		constexpr int chunkCount = 8;
		constexpr int floorSlotCount = 6;
		constexpr int obstacleSlotCount = 5;
		constexpr int leftWallIndex = 0;
		constexpr int rightWallIndex = 1;
		constexpr int floorStartIndex = 2;
		constexpr int obstacleStartIndex = floorStartIndex + floorSlotCount;
		constexpr float chunkLength = 24.0f;
		constexpr float floorSlotLength = chunkLength / static_cast<float>(floorSlotCount);
		constexpr float laneWidth = 10.0f;
		constexpr float floorThickness = 0.5f;
		constexpr float wallThickness = 0.45f;
		constexpr float wallHeight = 2.4f;
		constexpr float baseWallSpeed = 12.4f;
		constexpr float playerMaxSpeed = 14.0f;
		constexpr float chaseDistance = 18.0f;
		constexpr float mercyDistance = 5.0f;
		constexpr float resetBehindDistance = 18.0f;
		constexpr float initialChunkStartZ = 12.0f;
		constexpr float parkY = -80.0f;
		constexpr glm::vec4 wallColor{ 0.95f, 0.18f, 0.08f, 1.0f };

		uint32_t mix(uint32_t value) {
			value ^= value >> 16;
			value *= 0x7feb352du;
			value ^= value >> 15;
			value *= 0x846ca68bu;
			value ^= value >> 16;
			return value;
		}

		float chunkDifficulty(uint32_t serial) {
			return std::clamp(static_cast<float>(serial) / 16.0f, 0.0f, 1.0f);
		}
	}  // namespace

	RunnerSystem::RunnerSystem(entt::registry &registry, Prefabs::PrefabFactory &prefabFactory, PlayerSystem &playerSystem)
		: registry(registry), prefabFactory(prefabFactory), playerSystem(playerSystem) {}

	void RunnerSystem::initialize(uint32_t runSeed) {
		seed = runSeed;
		nextChunkSerial = 0;
		chunks.clear();
		chunks.resize(chunkCount);
		for (int index = 0; index < chunkCount; index++) {
			createChunk(chunks[index], initialChunkStartZ - static_cast<float>(index) * chunkLength, nextChunkSerial++);
		}

		killWallEntity = prefabFactory.createBoxVisual({ 0.0f, 2.0f, killPlaneZ },
			glm::identity<glm::quat>(),
			{ laneWidth + 1.0f, 4.0f, 0.5f },
			wallColor);
	}

	void RunnerSystem::createChunk(Chunk &chunk, float startZ, uint32_t serial) {
		chunk.serial = serial;
		chunk.entities.clear();
		chunk.entities.reserve(obstacleStartIndex + obstacleSlotCount);

		chunk.entities.push_back(prefabFactory.instantiate({ .type = PrefabKeys::Wall,
			.position = { -laneWidth * 0.5f - wallThickness * 0.5f, wallHeight * 0.5f, startZ - chunkLength * 0.5f },
			.rotation = glm::identity<glm::quat>(),
			.size = { wallThickness, wallHeight, chunkLength } }));
		chunk.entities.push_back(prefabFactory.instantiate({ .type = PrefabKeys::Wall,
			.position = { laneWidth * 0.5f + wallThickness * 0.5f, wallHeight * 0.5f, startZ - chunkLength * 0.5f },
			.rotation = glm::identity<glm::quat>(),
			.size = { wallThickness, wallHeight, chunkLength } }));
		for (int slot = 0; slot < floorSlotCount; slot++) {
			chunk.entities.push_back(prefabFactory.instantiate({ .type = PrefabKeys::Floor,
				.position = { 0.0f, parkY, 0.0f },
				.rotation = glm::identity<glm::quat>(),
				.size = { laneWidth, floorThickness, floorSlotLength } }));
		}
		for (int slot = 0; slot < obstacleSlotCount; slot++) {
			chunk.entities.push_back(prefabFactory.instantiate({ .type = PrefabKeys::Wall,
				.position = { 0.0f, parkY, 0.0f },
				.rotation = glm::identity<glm::quat>(),
				.size = { 2.6f, 1.2f, 1.15f } }));
		}

		placeChunk(chunk, startZ);
	}

	void RunnerSystem::resetRun() {
		killPlaneZ = playerSpawn.z + resetBehindDistance;
		distanceTravelled = 0.0f;
		nextChunkSerial = 0;
		for (int index = 0; index < static_cast<int>(chunks.size()); index++) {
			chunks[index].serial = nextChunkSerial++;
			placeChunk(chunks[index], initialChunkStartZ - static_cast<float>(index) * chunkLength);
		}
		if (killWallEntity != entt::null)
			moveEntity(killWallEntity, { 0.0f, 2.0f, killPlaneZ });

		playerSystem.resetPlayer(playerSpawn);
		auto &player = registry.get<Components::Player>(playerSystem.getPlayerEntity());
		player.yaw = 0.0f;
		player.pitch = 0.0f;
	}

	void RunnerSystem::update(float deltaTime) {
		const auto playerPosition = playerSystem.getPosition();
		distanceTravelled = std::max(0.0f, playerSpawn.z - playerPosition.z);
		bestDistance = std::max(bestDistance, distanceTravelled);

		const float wallGap = killPlaneZ - playerPosition.z;
		float wallSpeed = baseWallSpeed;
		if (wallGap > chaseDistance)
			wallSpeed += std::min((wallGap - chaseDistance) * 0.45f, playerMaxSpeed - baseWallSpeed + 5.0f);
		if (wallGap < mercyDistance)
			wallSpeed *= 0.35f;
		killPlaneZ -= wallSpeed * deltaTime;
		moveEntity(killWallEntity, { 0.0f, 2.0f, killPlaneZ });

		for (auto &chunk : chunks) {
			if (chunk.startZ - chunkLength > playerPosition.z + chunkLength) {
				chunk.serial = nextChunkSerial++;
				placeChunk(chunk, leadingChunkStart() - chunkLength);
			}
		}

		if (playerPosition.z >= killPlaneZ - 0.4f || playerPosition.y < -12.0f)
			resetRun();

		auto cameraView = registry.view<Cameras::Components::Camera>();
		float speedRatio = 0.0f;
		if (playerSystem.getPlayerEntity() != entt::null && registry.all_of<Components::Player>(playerSystem.getPlayerEntity())) {
			const auto &player = registry.get<Components::Player>(playerSystem.getPlayerEntity());
			const float horizontalSpeed = glm::length(glm::vec2(player.velocity.x, player.velocity.z));
			speedRatio = std::clamp((horizontalSpeed - 4.0f) / (player.groundSpeed * 1.35f - 4.0f), 0.0f, 1.0f);
		}
		for (auto cameraEntity : cameraView) {
			auto &camera = cameraView.get<Cameras::Components::Camera>(cameraEntity);
			camera.verticalFov = glm::radians(65.0f + 15.0f * speedRatio);
		}
	}

	std::string RunnerSystem::statusText() const {
		return fmt::format("drk runner | seed {} | distance {:.0f}m | best {:.0f}m | wall {:.1f}m",
			seed,
			distanceTravelled,
			bestDistance,
			std::max(0.0f, killPlaneZ - playerSystem.getPosition().z));
	}

	void RunnerSystem::placeChunk(Chunk &chunk, float startZ) {
		chunk.startZ = startZ;
		if (chunk.entities.size() < obstacleStartIndex + obstacleSlotCount)
			return;
		moveEntity(chunk.entities[leftWallIndex],
			{ -laneWidth * 0.5f - wallThickness * 0.5f, wallHeight * 0.5f, startZ - chunkLength * 0.5f });
		moveEntity(chunk.entities[rightWallIndex],
			{ laneWidth * 0.5f + wallThickness * 0.5f, wallHeight * 0.5f, startZ - chunkLength * 0.5f });
		configureChunk(chunk);
	}

	void RunnerSystem::configureChunk(Chunk &chunk) {
		for (int slot = 0; slot < floorSlotCount; slot++)
			parkEntity(chunk.entities[floorStartIndex + slot]);
		for (int slot = 0; slot < obstacleSlotCount; slot++)
			parkEntity(chunk.entities[obstacleStartIndex + slot]);

		const float difficulty = chunkDifficulty(chunk.serial);
		const uint32_t roll = mix(seed ^ chunk.serial);
		const int motif = chunk.serial < 2 ? 0 : static_cast<int>(roll % 4u);

		if (motif == 1) {
			for (int slot = 0; slot < floorSlotCount; slot++) {
				if (slot == 2 || (difficulty > 0.55f && slot == 3))
					continue;
				const float centerZ = chunk.startZ - floorSlotLength * (static_cast<float>(slot) + 0.5f);
				moveEntity(chunk.entities[floorStartIndex + slot], { 0.0f, -floorThickness * 0.5f, centerZ });
			}
			return;
		}

		for (int slot = 0; slot < floorSlotCount; slot++) {
			const float centerZ = chunk.startZ - floorSlotLength * (static_cast<float>(slot) + 0.5f);
			moveEntity(chunk.entities[floorStartIndex + slot], { 0.0f, -floorThickness * 0.5f, centerZ });
		}

		if (motif == 2) {
			for (int slot = 0; slot < obstacleSlotCount; slot++) {
				const float laneX = slot % 2 == 0 ? -2.9f : 2.9f;
				const float centerZ = chunk.startZ - 3.2f - static_cast<float>(slot) * 4.2f;
				moveEntity(chunk.entities[obstacleStartIndex + slot], { laneX, 0.6f, centerZ });
			}
		} else if (motif == 3) {
			for (int slot = 0; slot < obstacleSlotCount; slot++) {
				const float laneX = slot == 2 ? 0.0f : (slot % 2 == 0 ? -3.0f : 3.0f);
				const float centerZ = chunk.startZ - 4.0f - static_cast<float>(slot) * 3.8f;
				moveEntity(chunk.entities[obstacleStartIndex + slot], { laneX, 0.6f, centerZ });
			}
		}
	}

	void RunnerSystem::parkEntity(entt::entity entity) {
		moveEntity(entity, { 0.0f, parkY, 0.0f });
	}

	void RunnerSystem::moveEntity(entt::entity entity, glm::vec3 position) {
		if (entity == entt::null || !registry.all_of<Spatials::Components::Spatial<Spatials::Components::Relative>,
								Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity))
			return;
		auto &relative = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
		auto &absolute = registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity);
		relative.position = glm::vec4(position, 1.0f);
		absolute.position = glm::vec4(position, 1.0f);
		Spatials::Systems::SpatialSystem::makeDirty(registry, entity);
	}

	float RunnerSystem::leadingChunkStart() const {
		float leading = initialChunkStartZ;
		for (const auto &chunk : chunks) {
			leading = std::min(leading, chunk.startZ);
		}
		return leading;
	}
}  // namespace drk::Game::Systems
