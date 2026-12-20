#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <span>
#include <vulkan/vulkan.hpp>

#include "../Renderers/HudRenderer.hpp"
#include "EngineServices.hpp"

namespace drk::Game::Applications {
	// Base class of a standalone game executable: owns the window/swapchain
	// plumbing, the fixed-timestep physics loop and the per-frame Taskflow
	// system graph, renders the scene straight to the swapchain (no ImGui)
	// followed by a 2D HUD pass. A game derives from it and overrides the
	// on*() hooks below - it never has to duplicate the frame loop.
	//
	// Frame order (one iteration of run()):
	//   poll events -> physics addBodies -> onFrame -> node->physics sync ->
	//   [onFixedUpdate x N substeps] -> onPhysicsStepped -> physics->node sync
	//   -> onLateFrame -> system graph (uploads, stores, animation, spatial
	//   propagation, lights, draws) -> onSystemsUpdated -> scene render ->
	//   HUD render (onBuildHud) -> submit/present.
	//
	// See src/Sample/ for a minimal game and docs/NewGame.md for the guide.
	class GameApplication {
		public:
			explicit GameApplication(EngineServices &services);
			virtual ~GameApplication() = default;
			GameApplication(const GameApplication &) = delete;
			GameApplication &operator=(const GameApplication &) = delete;

			void run();

		protected:
			// Called once, before the first frame: create the camera (and
			// hand it to globalSystem.setCamera), lights, skybox, level,
			// pooled gameplay entities. windowExtent is valid here.
			virtual void onStart() = 0;
			// Once per rendered frame, after window events were polled and
			// newly declared physics bodies were registered. Sample input
			// here; latch edge-triggered inputs until onPhysicsStepped()
			// reports that a substep consumed them.
			virtual void onFrame(float frameTime) {}
			// Once per fixed physics substep (1/60 s), zero or several times
			// per rendered frame. Gameplay simulation goes here. Never read
			// Spatial<Absolute> from this hook: it is only recomputed once
			// per rendered frame.
			virtual void onFixedUpdate(float fixedDeltaTime) {}
			// After the substep loop; subSteps is how many ran this frame.
			virtual void onPhysicsStepped(int subSteps) {}
			// After physics results were written back to the nodes. Position
			// the camera here; interpolationAlpha blends the last two fixed
			// steps for smooth motion at any frame rate.
			virtual void onLateFrame(float frameTime, float interpolationAlpha) {}
			// Single-threaded, before the parallel part of the system graph:
			// touch registry.storage<T>() for every component type the game
			// adds and that a parallel task may first-touch (see
			// Engine/ComponentStorageWarmup.hpp for why).
			virtual void onWarmUpStorages(entt::registry &registry) {}
			// After the system graph ran, before rendering (diagnostics).
			virtual void onSystemsUpdated() {}
			// Screen-space HUD primitives for this frame (may be empty).
			virtual std::span<const Renderers::HudElement> onBuildHud(vk::Extent2D extent) { return {}; }

			// Asks the main loop to stop after the current frame.
			void requestQuit();

			EngineServices &services;
			const Windows::Window &window;
			Engine::EngineState &engineState;
			const Devices::DeviceContext &deviceContext;
			entt::registry &registry;
			Graphics::Graphics &graphics;
			Graphics::GlobalSystem &globalSystem;
			Scenes::Renderers::SceneRenderer &sceneRenderer;
			Scenes::Systems::SceneSystem &sceneSystem;
			Cameras::Systems::CameraSystem &cameraSystem;
			Spatials::Systems::SpatialSystem &spatialSystem;
			Textures::Systems::TextureSystem &textureSystem;
			Meshes::Systems::MeshSystem &meshSystem;
			Lights::Systems::PointLightSystem &pointLightSystem;
			Lights::Systems::DirectionalLightSystem &directionalLightSystem;
			Lights::Systems::SpotlightSystem &spotlightSystem;
			Lights::Systems::LightPerspectiveSystem &lightPerspectiveSystem;
			Physics::Systems::PhysicsSystem &physicsSystem;
			Graphics::Systems::GpuStatsSystem &gpuStatsSystem;
			Animations::Systems::AnimationSystem &animationSystem;
			Animations::Systems::BoneSpatialSystem &boneSpatialSystem;
			Assets::AssetManager &assetManager;

			vk::Extent2D windowExtent;
			Renderers::HudRenderer hudRenderer;

		private:
			bool shouldRecreateSwapchain = false;

			void onWindowSizeChanged(uint32_t width, uint32_t height);
			void targetSwapchain();
	};
}  // namespace drk::Game::Applications
