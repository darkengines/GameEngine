#define GLM_ENABLE_EXPERIMENTAL
#include "GameApplication.hpp"

#include <GLFW/glfw3.h>
#include <taskflow/taskflow.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <vector>

#include "../../Common/Components/Dirty.hpp"
#include "../../Draws/Systems/IDrawSystem.hpp"
#include "../../Engine/ComponentStorageWarmup.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Systems/IStorageSystem.hpp"

namespace drk::Game::Applications {
	GameApplication::GameApplication(EngineServices &services)
		: services(services)
		, window(services.window)
		, engineState(services.engineState)
		, deviceContext(services.deviceContext)
		, registry(services.registry)
		, graphics(services.graphics)
		, globalSystem(services.globalSystem)
		, sceneRenderer(services.sceneRenderer)
		, sceneSystem(services.sceneSystem)
		, cameraSystem(services.cameraSystem)
		, spatialSystem(services.spatialSystem)
		, textureSystem(services.textureSystem)
		, meshSystem(services.meshSystem)
		, pointLightSystem(services.pointLightSystem)
		, directionalLightSystem(services.directionalLightSystem)
		, spotlightSystem(services.spotlightSystem)
		, lightPerspectiveSystem(services.lightPerspectiveSystem)
		, physicsSystem(services.physicsSystem)
		, gpuStatsSystem(services.gpuStatsSystem)
		, animationSystem(services.animationSystem)
		, boneSpatialSystem(services.boneSpatialSystem)
		, assetManager(services.assetManager)
		, hudRenderer(services.deviceContext) {
		const auto &glfwWindow = window.GetWindow();
		glfwSetWindowUserPointer(glfwWindow, this);
		glfwSetWindowSizeCallback(glfwWindow,
			[](GLFWwindow *glfwWindow, int width, int height) {
				auto application = reinterpret_cast<GameApplication *>(glfwGetWindowUserPointer(glfwWindow));
				application->onWindowSizeChanged(width, height);
			});
	}

	void GameApplication::requestQuit() {
		glfwSetWindowShouldClose(window.GetWindow(), GLFW_TRUE);
	}

	void GameApplication::onWindowSizeChanged(uint32_t width, uint32_t height) {
		while (width == 0 || height == 0) {
			glfwGetFramebufferSize(window.GetWindow(), reinterpret_cast<int *>(&width), reinterpret_cast<int *>(&height));
			glfwWaitEvents();
		}
		if (windowExtent.width != width || windowExtent.height != height) {
			windowExtent.width = width;
			windowExtent.height = height;
			shouldRecreateSwapchain = true;
		}
	}

	void GameApplication::targetSwapchain() {
		const auto &swapchain = graphics.GetSwapchain();
		sceneRenderer.setTargetImageViews(
			{ .extent = swapchain.extent, .format = swapchain.imageFormat }, swapchain.imageViews);
		hudRenderer.setTarget(swapchain);
	}

	void GameApplication::run() {
		windowExtent = window.GetExtent();

		onStart();

		sceneRenderer.setTargetFinalLayout(vk::ImageLayout::ePresentSrcKHR);
		targetSwapchain();

		// Per-frame system graph, mirroring Root.cpp's (editor) shape: built
		// once, re-run every frame via the same executor. Independent systems
		// are declared as sibling tasks so Taskflow's work-stealing scheduler
		// actually parallelizes them. store() stays a single serial task (it
		// may lazily create new entt component pools - not safe to fan out);
		// updateStore() is a pure per-system read-existing/write-own-GPU-slot
		// pass, safe to fan out into a subflow.
		tf::Taskflow gameTaskflow("game");
		// frameState must outlive a single loop iteration (the taskflow's task
		// lambdas are built once, before the loop, and capture by reference) -
		// a pointer reseated each frame, mirroring Root.cpp's frameStatePtr.
		Engine::FrameState const *frameStatePtr = nullptr;
		// Same reason: captured by reference at graph-build time, reassigned
		// (not redeclared) each iteration.
		float frameTime = 0.0f;

		const auto &textureUpload =
			gameTaskflow.emplace([&]() { textureSystem.UploadTextures(); }).name("Texture upload");
		const auto &meshUpload =
			gameTaskflow.emplace([&]() { meshSystem.uploadMeshes(); }).succeed(textureUpload).name("Mesh upload");
		const auto &skinnedMeshUpload =
			gameTaskflow.emplace([&]() { animationSystem.storeMeshes(); }).succeed(meshUpload).name("Skinned mesh upload");

		const auto &storeTask = gameTaskflow
			.emplace([&]() {
				// Single-threaded, before any parallel sibling task this
				// frame can first-touch an entt component pool - see
				// Engine/ComponentStorageWarmup.hpp. The game adds its own
				// component types through onWarmUpStorages().
				Engine::warmUpComponentStorages(registry);
				onWarmUpStorages(registry);
				for (const auto &storageSystem : drk::Systems::IStorageSystem::storageSystems) {
					storageSystem->store();
				}
			})
			.succeed(meshUpload, skinnedMeshUpload)
			.name("Store allocation");

		gameTaskflow.emplace([&]() { globalSystem.update(); }).succeed(storeTask).name("Global system update");
		const auto &spatialPropagation =
			gameTaskflow.emplace([&]() { spatialSystem.PropagateChanges(); }).succeed(storeTask).name("Spatial propagation");

		// Bone-local animation channels are authored on the skeleton nodes, not
		// the scene root gameplay code moves - this must land before spatial
		// propagation composes the frame's world matrices.
		gameTaskflow.emplace([&]() { animationSystem.updateAnimations(frameTime); })
			.succeed(storeTask)
			.precede(spatialPropagation)
			.name("Animation update");

		const auto &boneSpatialPropagation = gameTaskflow.emplace([&]() { boneSpatialSystem.propagateChanges(); })
			.succeed(spatialPropagation)
			.name("Bone spatial propagation");

		const auto &createSkinnedMeshInstanceTask =
			gameTaskflow
				.emplace([&]() { animationSystem.createSkinnedMeshInstanceResources(engineState.getFrameIndex()); })
				.succeed(storeTask)
				.name("Create skinned mesh instance");

		const auto &updateSkinTask =
			gameTaskflow.emplace([&]() { animationSystem.updateSkins(frameStatePtr->commandBuffer); })
				.succeed(skinnedMeshUpload, createSkinnedMeshInstanceTask)
				.name("Skin update");

		const auto &cameraPass = gameTaskflow.emplace([&]() { cameraSystem.processDirtyItems(); })
			.succeed(spatialPropagation)
			.name("Camera dirty processing");
		// Directional/point/spotlight processDirtyItems() all emplace onto the
		// SAME shared SynchronizationState<Models::LightPerspective> pool
		// (their light-perspective sub-entities feed one GPU model type) - entt
		// pools are not safe to insert into from two threads at once even for
		// different entities, so these three must run one after another rather
		// than as parallel siblings. Camera has no such overlap (a disjoint
		// SynchronizationState<Models::Camera> pool) and stays parallel.
		const auto &directionalPass = gameTaskflow.emplace([&]() { directionalLightSystem.processDirtyItems(); })
			.succeed(spatialPropagation)
			.name("Directional light processing");
		const auto &pointPass = gameTaskflow.emplace([&]() { pointLightSystem.processDirtyItems(); })
			.succeed(directionalPass)
			.name("Point light processing");
		const auto &spotPass = gameTaskflow.emplace([&]() { spotlightSystem.processDirtyItems(); })
			.succeed(pointPass)
			.name("Spotlight processing");
		const auto &lightPerspectivePass = gameTaskflow.emplace([&]() { lightPerspectiveSystem.processDirtyItems(); })
			.succeed(spotPass)
			.name("Light perspective processing");

		const auto &emitDrawsTask = gameTaskflow
			.emplace([&]() {
				for (const auto &drawSystem : drk::Draws::Systems::IDrawSystem::drawSystems) {
					drawSystem->emitDraws();
				}
			})
			.succeed(spatialPropagation, lightPerspectivePass)
			.name("Emit draws");

		const auto &dirtyDrawTask =
			gameTaskflow.emplace([&]() { meshSystem.processDirtyDraws(); }).succeed(emitDrawsTask).name("Mesh dirty draws");
		const auto &updateShadowDrawsTask = gameTaskflow.emplace([&]() { sceneSystem.updateShadowDraws(); })
			.succeed(emitDrawsTask)
			.name("Update shadow draws");
		const auto &updateDrawsTask =
			gameTaskflow.emplace([&]() { sceneSystem.updateDraws(); }).succeed(dirtyDrawTask).name("Update scene draws");

		// Flush to GPU last: must see every value the passes above computed.
		gameTaskflow
			.emplace([&](tf::Subflow &storeUpdateSubflow) {
				for (const auto &storageSystem : drk::Systems::IStorageSystem::storageSystems) {
					storeUpdateSubflow.emplace([&storageSystem]() { storageSystem->updateStore(); });
				}
			})
			.succeed(storeTask, cameraPass, lightPerspectivePass, updateShadowDrawsTask, updateDrawsTask, boneSpatialPropagation)
			.name("Store update");

		tf::Executor executor;

		auto currentTime = std::chrono::high_resolution_clock::now();
		vk::ResultValue<uint32_t> swapchainImageAcquisitionResult(vk::Result::eSuccess, 0);

		// DRK_FRAMETIME=1: frame pacing report every ~600 frames.
		const bool profileFrameTimes = std::getenv("DRK_FRAMETIME") != nullptr;
		std::vector<float> frameSamples;
		// DRK_EXIT_AFTER=<frames>: closes cleanly after N frames - lets a
		// launch be verified (no crash, runs stably) without manual play, the
		// same test-hook convention used in the editor (Applications/Root.cpp).
		const long exitAfterFrames = std::getenv("DRK_EXIT_AFTER") ? std::atol(std::getenv("DRK_EXIT_AFTER")) : 0;
		long frameNumber = 0;

		while (!glfwWindowShouldClose(window.GetWindow())) {
			globalSystem.GlobalSynchronizationState.Reset();
			glfwPollEvents();

			auto newTime = std::chrono::high_resolution_clock::now();
			frameTime = std::chrono::duration<float, std::chrono::seconds::period>(newTime - currentTime).count();
			currentTime = newTime;
			gpuStatsSystem.update(frameTime);

			physicsSystem.addBodies(registry);
			onFrame(frameTime);
			physicsSystem.syncNodeToPhysics(registry);
			const auto subSteps =
				physicsSystem.stepPhysics(frameTime, [&](float fixedDeltaTime) { onFixedUpdate(fixedDeltaTime); });
			onPhysicsStepped(subSteps);
			physicsSystem.syncPhysicsToNode(registry);
			onLateFrame(frameTime, physicsSystem.getInterpolationAlpha());

			if (profileFrameTimes) {
				frameSamples.push_back(frameTime);
				if (frameSamples.size() >= 600) {
					auto sorted = frameSamples;
					std::sort(sorted.begin(), sorted.end());
					float sum = 0.0f;
					int spikes = 0;
					for (const auto sample : sorted) {
						sum += sample;
						if (sample > 0.020f)
							spikes++;
					}
					std::cout << "frametime ms avg " << (sum / sorted.size()) * 1000.0f << " p50 "
							  << sorted[sorted.size() / 2] * 1000.0f << " p95 "
							  << sorted[(sorted.size() * 95) / 100] * 1000.0f << " max " << sorted.back() * 1000.0f
							  << " spikes>20ms " << spikes << " fps " << sorted.size() / sum << "\n";
					std::cout.flush();
					frameSamples.clear();
				}
			}

			frameStatePtr = &engineState.getCurrentFrameState();
			const auto &fence = frameStatePtr->fence;
			const auto &waitForFenceResult = deviceContext.device.waitForFences(1, &fence, VK_TRUE, UINT64_MAX);
			const auto &resetFenceResult = deviceContext.device.resetFences(1, &fence);

			if (!shouldRecreateSwapchain)
				swapchainImageAcquisitionResult = graphics.AcquireSwapchainImageIndex();
			if (shouldRecreateSwapchain || swapchainImageAcquisitionResult.result == vk::Result::eSuboptimalKHR ||
				swapchainImageAcquisitionResult.result == vk::Result::eErrorOutOfDateKHR) {
				graphics.RecreateSwapchain(windowExtent);
				targetSwapchain();
				shouldRecreateSwapchain = false;
				swapchainImageAcquisitionResult = graphics.AcquireSwapchainImageIndex();
			}

			frameStatePtr->commandBuffer.reset();
			vk::CommandBufferBeginInfo commandBufferBeginInfo = {};
			const auto &beginResult = frameStatePtr->commandBuffer.begin(&commandBufferBeginInfo);

			executor.run(gameTaskflow).wait();

			onSystemsUpdated();

			registry.clear<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Relative>>>();
			registry.clear<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Absolute>>>();

			sceneRenderer.render(swapchainImageAcquisitionResult.value, frameStatePtr->commandBuffer);
			hudRenderer.render(swapchainImageAcquisitionResult.value,
				frameStatePtr->commandBuffer,
				onBuildHud({ windowExtent.width, windowExtent.height }));

			frameStatePtr->commandBuffer.end();

			vk::PipelineStageFlags submissionWaitDstStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput;
			vk::SubmitInfo submitInfo = {
				.waitSemaphoreCount = 1,
				.pWaitSemaphores = &frameStatePtr->imageReadySemaphore,
				.pWaitDstStageMask = &submissionWaitDstStageMask,
				.commandBufferCount = 1,
				.pCommandBuffers = &frameStatePtr->commandBuffer,
				.signalSemaphoreCount = 1,
				.pSignalSemaphores = &frameStatePtr->imageRenderedSemaphore,
			};
			deviceContext.GraphicQueue.submit({ submitInfo }, frameStatePtr->fence);

			try {
				const auto &presentResult = graphics.Present(swapchainImageAcquisitionResult.value);
				if (presentResult == vk::Result::eSuboptimalKHR)
					shouldRecreateSwapchain = true;
			} catch (const vk::OutOfDateKHRError &) {
				shouldRecreateSwapchain = true;
			}

			engineState.incrementFrameIndex();

			frameNumber++;
			if (exitAfterFrames > 0 && frameNumber >= exitAfterFrames)
				requestQuit();
		}

		deviceContext.device.waitIdle();
	}
}  // namespace drk::Game::Applications
