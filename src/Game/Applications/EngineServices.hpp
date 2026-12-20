#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>

#include "../../Animations/Systems/AnimationSystem.hpp"
#include "../../Animations/Systems/BoneSpatialSystem.hpp"
#include "../../Assets/AssetManager.hpp"
#include "../../Cameras/Systems/CameraSystem.hpp"
#include "../../Devices/DeviceContext.hpp"
#include "../../Engine/EngineState.hpp"
#include "../../Graphics/GlobalSystem.hpp"
#include "../../Graphics/Graphics.hpp"
#include "../../Graphics/Systems/GpuStatsSystem.hpp"
#include "../../Lights/Systems/DirectionalLightSystem.hpp"
#include "../../Lights/Systems/LightPerspectiveSystem.hpp"
#include "../../Lights/Systems/LightSystem.hpp"
#include "../../Lights/Systems/PointLightSystem.hpp"
#include "../../Lights/Systems/SpotlightSystem.hpp"
#include "../../Meshes/Systems/MeshSystem.hpp"
#include "../../Physics/Systems/PhysicsSystem.hpp"
#include "../../Scenes/Renderers/SceneRenderer.hpp"
#include "../../Scenes/Systems/SceneSystem.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../../Textures/Systems/TextureSystem.hpp"
#include "../../Windows/Window.hpp"

namespace drk::Game::Applications {
	// Every engine system a standalone game needs, resolved once by the Fruit
	// injector (see GameExtensions.hpp) and handed to the game as a single
	// constructor argument. A game class therefore only ever declares
	// `MyGame(EngineServices &services)` - adding an engine system here never
	// changes a game's constructor signature.
	struct EngineServices {
		EngineServices(const Windows::Window &window,
			Engine::EngineState &engineState,
			const Devices::DeviceContext &deviceContext,
			entt::registry &registry,
			Graphics::Graphics &graphics,
			Graphics::GlobalSystem &globalSystem,
			Scenes::Renderers::SceneRenderer &sceneRenderer,
			Scenes::Systems::SceneSystem &sceneSystem,
			Cameras::Systems::CameraSystem &cameraSystem,
			Spatials::Systems::SpatialSystem &spatialSystem,
			Textures::Systems::TextureSystem &textureSystem,
			Meshes::Systems::MeshSystem &meshSystem,
			Lights::Systems::PointLightSystem &pointLightSystem,
			Lights::Systems::DirectionalLightSystem &directionalLightSystem,
			Lights::Systems::SpotlightSystem &spotlightSystem,
			Lights::Systems::LightPerspectiveSystem &lightPerspectiveSystem,
			Physics::Systems::PhysicsSystem &physicsSystem,
			Graphics::Systems::GpuStatsSystem &gpuStatsSystem,
			Animations::Systems::AnimationSystem &animationSystem,
			Animations::Systems::BoneSpatialSystem &boneSpatialSystem,
			Assets::AssetManager &assetManager)
			: window(window)
			, engineState(engineState)
			, deviceContext(deviceContext)
			, registry(registry)
			, graphics(graphics)
			, globalSystem(globalSystem)
			, sceneRenderer(sceneRenderer)
			, sceneSystem(sceneSystem)
			, cameraSystem(cameraSystem)
			, spatialSystem(spatialSystem)
			, textureSystem(textureSystem)
			, meshSystem(meshSystem)
			, pointLightSystem(pointLightSystem)
			, directionalLightSystem(directionalLightSystem)
			, spotlightSystem(spotlightSystem)
			, lightPerspectiveSystem(lightPerspectiveSystem)
			, physicsSystem(physicsSystem)
			, gpuStatsSystem(gpuStatsSystem)
			, animationSystem(animationSystem)
			, boneSpatialSystem(boneSpatialSystem)
			, assetManager(assetManager) {}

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
	};
}  // namespace drk::Game::Applications
