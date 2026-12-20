#pragma once
#include <fruit/fruit.h>

#include <exception>
#include <iostream>

#include "../../Animations/Extensions.hpp"
#include "../../Applications/CrashDiagnostics.hpp"
#include "../../Assets/Extensions.hpp"
#include "../../BoundingVolumes/Extensions.hpp"
#include "../../Buffers/Extensions.hpp"
#include "../../Cameras/Extensions.hpp"
#include "../../Devices/Extensions.hpp"
#include "../../Draws/Systems/IDrawSystem.hpp"
#include "../../Engine/Extensions.hpp"
#include "../../Extensions.hpp"
#include "../../Frustums/Extensions.hpp"
#include "../../Graphics/Extentions.hpp"
#include "../../Lights/Extensions.hpp"
#include "../../Lines/Extensions.hpp"
#include "../../Materials/Extensions.hpp"
#include "../../Meshes/Extensions.hpp"
#include "../../Nodes/Extensions.hpp"
#include "../../Physics/PhysicsExtensions.hpp"
#include "../../Points/Extensions.hpp"
#include "../../Scenes/Extensions.hpp"
#include "../../Spatials/Extensions.hpp"
#include "../../Systems/IStorageSystem.hpp"
#include "../../Textures/Extensions.hpp"
#include "../../Windows/Extensions.hpp"
#include "EngineServices.hpp"

// Include this header from exactly one translation unit per executable (the
// one defining main()): the per-module Extensions.hpp headers it pulls in
// define non-inline functions.
namespace drk::Game::Applications {
	// Fruit component wiring every engine module a standalone game uses and
	// exposing them bundled as EngineServices.
	inline fruit::Component<EngineServices, entt::registry> addEngineServices() {
		return fruit::createComponent()
			.registerConstructor<EngineServices(const Windows::Window &window,
				Engine::EngineState &engineState,
				const Devices::DeviceContext &deviceContext,
				entt::registry &registry,
				drk::Graphics::Graphics &graphics,
				drk::Graphics::GlobalSystem &globalSystem,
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
				drk::Graphics::Systems::GpuStatsSystem &gpuStatsSystem,
				Animations::Systems::AnimationSystem &animationSystem,
				Animations::Systems::BoneSpatialSystem &boneSpatialSystem,
				Assets::AssetManager &assetManager)>()
			.install(drk::Assets::addAssets)
			.install(drk::addRegistry)
			.install(drk::Windows::addWindows)
			.install(drk::Engine::addEngine)
			.install(drk::Devices::addDevices)
			.install(drk::Textures::addTextures)
			.install(drk::Materials::addMaterials)
			.install(drk::Meshes::addMeshes)
			.install(drk::Buffers::addBuffers)
			.install(drk::Spatials::addSpatials)
			.install(drk::Nodes::addObjects)
			.install(drk::Cameras::addCameras)
			.install(drk::Graphics::addGraphics)
			.install(drk::Scenes::addScenes)
			.install(drk::Lights::addLights)
			.install(drk::Points::addPoints)
			.install(drk::Frustums::addFrustums)
			.install(drk::BoundingVolumes::addBoundingVolumes)
			.install(drk::Lines::addLines)
			.install(drk::Animations::addAnimation)
			.install(drk::Physics::addPhysics);
	}

	// Whole main() of a game in one call: installs crash diagnostics, builds
	// the engine through the injector, constructs TGame (any class deriving
	// from GameApplication with a `TGame(EngineServices &)` constructor),
	// lets `configure(game)` apply command-line options, then runs the loop.
	// The game is constructed on the stack AFTER the injector and destroyed
	// BEFORE it, so everything it owns is released while the device is alive.
	template <typename TGame, typename TConfigure>
	int runGameApplication(TConfigure &&configure) {
		drk::Applications::installCrashDiagnostics();
		try {
			fruit::Injector<EngineServices, entt::registry> injector(addEngineServices);

			drk::Systems::IStorageSystem::storageSystems = injector.getMultibindings<drk::Systems::IStorageSystem>();
			drk::Draws::Systems::IDrawSystem::drawSystems = injector.getMultibindings<drk::Draws::Systems::IDrawSystem>();

			TGame game(injector.get<EngineServices &>());
			configure(game);
			game.run();
		} catch (const std::exception &exception) {
			std::cerr << "Fatal: " << exception.what() << std::endl;
			return 1;
		}
		return 0;
	}

	template <typename TGame>
	int runGameApplication() {
		return runGameApplication<TGame>([](TGame &) {});
	}
}  // namespace drk::Game::Applications
