#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <GLFW/glfw3.h>
#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtx/quaternion.hpp>

#include <optional>
#include <string>
#include <vector>

#include "../Game/Applications/GameApplication.hpp"
#include "../Game/Levels/ArenaBuilder.hpp"
#include "../Game/Levels/LevelSerializer.hpp"
#include "../Game/Prefabs/PrefabFactory.hpp"
#include "../Lights/Components/Light.hpp"
#include "../Physics/Components/Body.hpp"
#include "../Physics/ObjectLayerPairFilter.hpp"
#include "../Skyboxes/SkyboxLoader.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "../Spatials/Systems/SpatialSystem.hpp"

namespace drk::Sample {
	// Smallest useful game on this engine - copy this directory to start a
	// new one (see docs/NewGame.md). It shows each GameApplication hook:
	//   onStart       camera, sun, skybox, level (JSON or built-in arena),
	//                 lights, a few dynamic physics boxes
	//   onFrame       keyboard sampling (Escape quits, Left/Right steer)
	//   onFixedUpdate deterministic simulation (the camera orbit angle)
	//   onLateFrame   interpolated camera placement
	//   onBuildHud    2D overlay primitives
	class SampleGame : public Game::Applications::GameApplication {
		public:
			explicit SampleGame(Game::Applications::EngineServices &services)
				: GameApplication(services), prefabFactory(registry) {}

			void setLevelPath(std::optional<std::string> path) { levelPath = std::move(path); }

		protected:
			void onStart() override {
				cameraEntity = cameraSystem.createCamera({ 0.0f, orbitHeight, orbitRadius, 1.0f },
					glm::vec4{ 0.0f, 0.0f, -1.0f, 0.0f },
					glm::vec4{ 0.0f, 1.0f, 0.0f, 0.0f },
					glm::radians(65.0f),
					windowExtent.width / static_cast<float>(windowExtent.height),
					0.1f,
					1000.0f);
				globalSystem.setCamera(cameraEntity);

				// Sun: directional light with cascaded shadow maps.
				directionalLightSystem.createDirectionalLight({ -0.45f, -1.0f, -0.3f }, { 1.9f, 1.75f, 1.5f });

				// Paths are relative to the build directory, the engine's run
				// convention (see AGENTS.md).
				sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadCubemapCross(deviceContext, "../../../assets/skybox.png"));

				// A level authored in the editor (drk) when a path is given,
				// the built-in arena otherwise. Both come with static colliders.
				std::vector<Game::Levels::PointLightSpec> pointLights;
				if (levelPath.has_value()) {
					auto loaded = Game::Levels::LevelSerializer::load(registry, prefabFactory, *levelPath, true);
					pointLights = loaded.pointLights;
				} else {
					Game::Levels::buildArena(prefabFactory);
				}

				// There is no ambient term: without authored lights, three
				// offset point lights keep vertical faces from being black.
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

				// Dynamic rigid bodies: a visual node plus a Physics Body
				// component. PhysicsSystem::addBodies creates the Jolt body
				// on the next frame and then drives the node's transform.
				for (int index = 0; index < 6; index++) {
					const glm::vec3 size{ 1.0f };
					const glm::vec3 position{ 5.0f + 0.35f * index, 4.0f + 1.6f * index, 3.0f - 0.25f * index };
					const auto boxEntity = prefabFactory.createBoxVisual(
						position, glm::identity<glm::quat>(), size, { 0.9f, 0.45f + 0.08f * index, 0.15f, 1.0f });
					Physics::Components::Body body{ .motionType = JPH::EMotionType::Dynamic,
						.mass = 10.0f,
						.collisionLayer = Physics::Layers::MOVING,
						.restitution = 0.3f };
					JPH::BoxShapeSettings shapeSettings(JPH::Vec3(size.x * 0.5f, size.y * 0.5f, size.z * 0.5f));
					shapeSettings.SetEmbedded();
					body.shape = shapeSettings.Create().Get();
					registry.emplace<Physics::Components::Body>(boxEntity, body);
				}

				glfwSetWindowTitle(window.GetWindow(), "drk sample | Left/Right: orbit direction | Escape: quit");
			}

			void onFrame(float frameTime) override {
				const auto glfwWindow = window.GetWindow();
				if (glfwGetKey(glfwWindow, GLFW_KEY_ESCAPE) == GLFW_PRESS)
					requestQuit();
				if (glfwGetKey(glfwWindow, GLFW_KEY_LEFT) == GLFW_PRESS)
					orbitDirection = -1.0f;
				if (glfwGetKey(glfwWindow, GLFW_KEY_RIGHT) == GLFW_PRESS)
					orbitDirection = 1.0f;
			}

			void onFixedUpdate(float fixedDeltaTime) override {
				previousOrbitAngle = orbitAngle;
				orbitAngle += orbitDirection * orbitSpeed * fixedDeltaTime;
				elapsedTime += fixedDeltaTime;
			}

			void onLateFrame(float frameTime, float interpolationAlpha) override {
				// Blend the last two fixed steps: smooth at any frame rate.
				const float angle = glm::mix(previousOrbitAngle, orbitAngle, glm::clamp(interpolationAlpha, 0.0f, 1.0f));
				const glm::vec3 eye{ std::sin(angle) * orbitRadius, orbitHeight, std::cos(angle) * orbitRadius };
				// The camera looks down -Z by default: yaw to face the
				// origin, then pitch down towards the floor.
				const float pitch = -std::atan2(orbitHeight - 1.0f, orbitRadius);
				auto &cameraSpatial =
					registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(cameraEntity);
				cameraSpatial.position = glm::vec4(eye, 1.0f);
				cameraSpatial.rotation = glm::quat(glm::vec3(pitch, angle, 0.0f));
				Spatials::Systems::SpatialSystem::makeDirty(registry, cameraEntity);
			}

			std::span<const Game::Renderers::HudElement> onBuildHud(vk::Extent2D extent) override {
				// Coordinates are Vulkan NDC (-1..1, y down), sizes are half
				// extents; circle = 1 draws an anti-aliased disc.
				const float width = static_cast<float>(extent.width);
				const float height = static_cast<float>(extent.height);
				hudElements.clear();
				hudElements.push_back({ { 0.0f, 0.0f }, { 7.0f / width, 7.0f / height }, { 1.0f, 1.0f, 1.0f, 0.9f }, 1.0f });
				// Bottom-left bar filling up over a 10 second cycle.
				const float barHalfWidth = 120.0f / width;
				const float barHalfHeight = 8.0f / height;
				const glm::vec2 barCenter{ -1.0f + 40.0f / width + barHalfWidth, 1.0f - 40.0f / height - barHalfHeight };
				const float ratio = std::fmod(elapsedTime, 10.0f) / 10.0f;
				hudElements.push_back({ barCenter, { barHalfWidth, barHalfHeight }, { 0.02f, 0.02f, 0.02f, 0.6f }, 0.0f });
				hudElements.push_back({ { barCenter.x - barHalfWidth * (1.0f - ratio), barCenter.y },
					{ barHalfWidth * ratio, barHalfHeight * 0.6f },
					{ 0.3f, 0.85f, 0.4f, 0.9f },
					0.0f });
				return hudElements;
			}

			Game::Prefabs::PrefabFactory prefabFactory;
			std::optional<std::string> levelPath;
			entt::entity cameraEntity = entt::null;
			std::vector<Game::Renderers::HudElement> hudElements;

			const float orbitRadius = 26.0f;
			const float orbitHeight = 11.0f;
			const float orbitSpeed = 0.25f;  // radians per second
			float orbitDirection = 1.0f;
			float orbitAngle = 0.0f;
			float previousOrbitAngle = 0.0f;
			float elapsedTime = 0.0f;
	};
}  // namespace drk::Sample
