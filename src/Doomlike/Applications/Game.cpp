#define GLM_ENABLE_EXPERIMENTAL
#include "Game.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <glm/gtc/constants.hpp>

#include <cstdlib>
#include <iostream>

#include "../../Common/Components/Dirty.hpp"
#include "../../Lights/Components/Light.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Skyboxes/SkyboxLoader.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Models/Spatial.hpp"
#include "../../Stores/StoreItem.hpp"
#include "../../Game/Components/PrefabInstance.hpp"
#include "../../Game/Levels/ArenaBuilder.hpp"
#include "../../Game/Levels/LevelSerializer.hpp"

namespace drk::Game::Applications {
	namespace {
		// Diagnostic (DRK_DUMP_CORRIDOR=1): prints, for each corridor prefab,
		// the ECS spatials, composed model matrices and the GPU-store copy the
		// shaders actually read - to locate where a bad transform originates.
		void dumpCorridorDiagnostics(entt::registry &registry, Engine::EngineState &engineState) {
			const auto frameIndex = engineState.getFrameIndex();
			auto view = registry.view<Components::PrefabInstance>();
			view.each([&](entt::entity rootEntity, const Components::PrefabInstance &instance) {
				if (instance.type != "Corridor")
					return;
				std::cout << "=== Corridor root " << static_cast<uint32_t>(rootEntity)
						  << " (frame index " << frameIndex << ") ===\n";
				auto dumpEntity = [&](entt::entity entity, const char *label) {
					const auto &relative =
						registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
					const auto &absolute =
						registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity);
					std::cout << label << " e" << static_cast<uint32_t>(entity) << " rel p(" << relative.position.x
							  << "," << relative.position.y << "," << relative.position.z << ") s("
							  << relative.scale.x << "," << relative.scale.y << "," << relative.scale.z << ")"
							  << " | abs p(" << absolute.position.x << "," << absolute.position.y << ","
							  << absolute.position.z << ") rot(w" << absolute.rotation.w << " " << absolute.rotation.x
							  << "," << absolute.rotation.y << "," << absolute.rotation.z << ") s("
							  << absolute.scale.x << "," << absolute.scale.y << "," << absolute.scale.z << ")"
							  << " | model T(" << absolute.model[3][0] << "," << absolute.model[3][1] << ","
							  << absolute.model[3][2] << ") Y(" << absolute.model[1][0] << "," << absolute.model[1][1]
							  << "," << absolute.model[1][2] << ")";
					if (auto *storeItem = registry.try_get<Stores::StoreItem<Spatials::Models::Spatial>>(entity)) {
						const auto *stored = storeItem->frameStoreItems[frameIndex].pItem;
						std::cout << " | store T(" << stored->model[3][0] << "," << stored->model[3][1] << ","
								  << stored->model[3][2] << ") Y(" << stored->model[1][0] << "," << stored->model[1][1]
								  << "," << stored->model[1][2] << ")";
					} else {
						std::cout << " | store <none>";
					}
					std::cout << "\n";
				};
				dumpEntity(rootEntity, "root ");
				const auto &node = registry.get<Nodes::Components::Node>(rootEntity);
				int childIndex = 0;
				for (auto child : node.children) {
					dumpEntity(child, childIndex == 0 ? "floor" : "wall ");
					childIndex++;
				}
			});
			std::cout.flush();
		}
	}  // namespace
	Game::Game(EngineServices &services)
		: GameApplication(services)
		, inputController(window)
		, prefabFactory(registry)
		, materialLibrary(registry, "../../../assets/materials")
		, decalFactory(registry)
		, playerSystem(registry, engineState, physicsSystem, prefabFactory)
		, enemySystem(registry, engineState, prefabFactory, playerSystem, assetManager)
		, waveSystem(registry, enemySystem, playerSystem)
		, runnerSystem(registry, prefabFactory, playerSystem)
		, hudSystem(registry, playerSystem, gpuStatsSystem)
		, pickupSystem(registry, playerSystem)
		, playerBehaviorSystem(playerSystem)
		, rusherBehaviorSystem(registry, enemySystem, playerSystem)
		, shooterBehaviorSystem(registry, enemySystem, playerSystem)
		, walkerBehaviorSystem(registry, enemySystem, playerSystem)
		, centipedeBehaviorSystem(registry, enemySystem, playerSystem)
		, waveBehaviorSystem(waveSystem)
		, pickupBehaviorSystem(pickupSystem) {}

	void Game::onStart() {
		auto defaultCamera = cameraSystem.createCamera({ 0.0f, 3.0f, 8.0f, 1.0f },
			glm::vec4{ 0.0f, 0.0f, -1.0f, 0.0f },
			glm::vec4{ 0.0f, 1.0f, 0.0f, 0.0f },
			glm::radians(65.0f),
			windowExtent.width / static_cast<float>(windowExtent.height),
			0.1f,
			1000.0f);
		globalSystem.setCamera(defaultCamera);

		// Sun: directional light with cascaded shadow maps.
		directionalLightSystem.createDirectionalLight({ -0.45f, -1.0f, -0.3f }, { 1.9f, 1.75f, 1.5f });

		// Skybox: horizontal-cross layout authored as a single file. The path
		// is relative to the build directory (drkgame's run convention -
		// see AGENTS.md), matching how level JSON files are referenced.
		sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadCubemapCross(deviceContext, "../../../assets/skybox.png"));

		// Load the authored level when a path is given; otherwise the built-in
		// arena. Markers configure spawns, pillars feed enemy avoidance.
		std::vector<glm::vec4> obstacles;
		glm::vec3 playerSpawn{ 0.0f, 1.0f, 12.0f };
		std::vector<Levels::PointLightSpec> pointLights;
		if (runnerMode) {
			playerSpawn = runnerSystem.getPlayerSpawn();
		} else if (levelPath.has_value()) {
			auto loaded =
				Levels::LevelSerializer::load(registry, prefabFactory, *levelPath, true, &materialLibrary, &decalFactory);
			obstacles = loaded.obstacleDiscs;
			if (loaded.playerSpawn.has_value())
				playerSpawn = *loaded.playerSpawn;
			waveSystem.setSpawnPoints(loaded.enemySpawnPoints);
			pickupSystem.setPickups(loaded.healthPickups);
			pointLights = loaded.pointLights;
		} else {
			obstacles = Levels::buildArena(prefabFactory);
		}

		// Authored lights when the level has them; otherwise three offset
		// lights so vertical faces are never fully unlit (no ambient term).
		if (pointLights.empty()) {
			const glm::vec4 defaultColor{ 256.0f, 256.0f, 256.0f, 1.0f };
			pointLights = { { { 0.0f, 14.0f, 0.0f }, defaultColor },
				{ { -15.0f, 8.0f, -15.0f }, defaultColor },
				{ { 15.0f, 8.0f, 15.0f }, defaultColor } };
		}
		for (const auto &pointLight : pointLights) {
			auto pointLightEntity = pointLightSystem.createPointLight();
			auto &lightSpatial =
				registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(pointLightEntity);
			lightSpatial.position = glm::vec4(pointLight.position, 1.0f);
			auto &light = registry.get<Lights::Components::Light>(pointLightEntity);
			light.ambientColor = light.diffuseColor = light.specularColor = pointLight.color;
			Spatials::Systems::SpatialSystem::makeDirty(registry, pointLightEntity);
		}
		waveSystem.setPlayerSpawn(playerSpawn);
		playerSystem.createPlayer(playerSpawn);
		enemySystem.initialize();
		enemySystem.setObstacles(obstacles);
		if (runnerMode) {
			runnerSystem.initialize();
			runnerSystem.resetRun();
		}

		inputController.initialize();
	}

	void Game::onFrame(float frameTime) {
		const auto input = inputController.poll();
		if (input.quit)
			requestQuit();

		playerSystem.handleLook(input);

		if (input.debugSpawn >= 0) {
			const auto &player = registry.get<drk::Game::Components::Player>(playerSystem.getPlayerEntity());
			const auto forward = glm::angleAxis(player.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(0.0f, 0.0f, -1.0f);
			const auto spawnPosition = playerSystem.getPosition() + forward * 7.0f + glm::vec3(0.0f, 1.0f, 0.0f);
			enemySystem.spawn(input.debugSpawn == 0 ? drk::Game::Components::EnemyType::Walker
													: drk::Game::Components::EnemyType::Centipede,
				spawnPosition,
				1.0f);
		}

		// Edge-triggered inputs are latched until a physics substep consumes
		// them: at high frame rates most rendered frames run zero substeps
		// and unlatched presses would be lost.
		pendingJump |= input.jumpPressed;
		pendingDash |= input.dashPressed;
		pendingFire |= input.firePressed;
		if (input.weaponSelect >= 0)
			pendingWeaponSelect = input.weaponSelect;
		fixedInput = input;
		fixedInput.jumpPressed = pendingJump;
		fixedInput.dashPressed = pendingDash;
		fixedInput.firePressed = pendingFire;
		fixedInput.weaponSelect = pendingWeaponSelect;

		if (runnerMode)
			runnerSystem.update(frameTime);
	}

	void Game::onFixedUpdate(float fixedDeltaTime) {
		// Player input is the one behavior that needs more than dt (see
		// PlayerBehaviorSystem::setInput). The 4 enemy behaviors move enemies
		// first, then EnemySystem::update() handles what's common to every
		// type (hit-flash decay, projectile flight/hit detection) - that
		// ordering is why enemies aren't (yet) folded into a single generic
		// IBehaviorSystem loop.
		playerBehaviorSystem.setInput(fixedInput);
		playerBehaviorSystem.fixedUpdate(fixedDeltaTime);
		if (!runnerMode) {
			rusherBehaviorSystem.fixedUpdate(fixedDeltaTime);
			shooterBehaviorSystem.fixedUpdate(fixedDeltaTime);
			walkerBehaviorSystem.fixedUpdate(fixedDeltaTime);
			centipedeBehaviorSystem.fixedUpdate(fixedDeltaTime);
			enemySystem.update(fixedDeltaTime);
			waveBehaviorSystem.fixedUpdate(fixedDeltaTime);
		}
		pickupBehaviorSystem.fixedUpdate(fixedDeltaTime);
	}

	void Game::onPhysicsStepped(int subSteps) {
		if (subSteps > 0) {
			pendingJump = false;
			pendingDash = false;
			pendingFire = false;
			pendingWeaponSelect = -1;
		}
	}

	void Game::onLateFrame(float frameTime, float interpolationAlpha) {
		playerSystem.syncCamera(interpolationAlpha);

		hudRefreshLeft -= frameTime;
		if (hudRefreshLeft <= 0.0f) {
			// WM_SETTEXT can stall the pipeline for milliseconds on
			// Windows: only touch the title when the text really changed.
			static std::string lastTitle;
			auto title = runnerMode ? runnerSystem.statusText() : waveSystem.statusText();
			if (title != lastTitle) {
				glfwSetWindowTitle(window.GetWindow(), title.c_str());
				lastTitle = std::move(title);
			}
			hudRefreshLeft = 0.25f;
		}
	}

	void Game::onWarmUpStorages(entt::registry &registry) {
		// The doomlike's own component types reachable from the parallel
		// part of the frame graph - see Engine/ComponentStorageWarmup.hpp.
		registry.storage<drk::Game::Components::Player>();
	}

	void Game::onSystemsUpdated() {
		static int diagnosticFramesLeft = std::getenv("DRK_DUMP_CORRIDOR") != nullptr ? 5 : 0;
		if (diagnosticFramesLeft > 0 && --diagnosticFramesLeft == 0)
			dumpCorridorDiagnostics(registry, engineState);
	}

	std::span<const Renderers::HudElement> Game::onBuildHud(vk::Extent2D extent) {
		return hudSystem.buildElements(extent);
	}
}  // namespace drk::Game::Applications
