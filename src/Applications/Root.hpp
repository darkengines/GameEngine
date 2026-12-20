#pragma once
#include <GLFW/glfw3.h>
#include <imgui_internal.h>

#include <boost/di.hpp>
#include <memory>
#include <semaphore>
#include <taskflow/taskflow.hpp>

#include "../Animations/Systems/AnimationSystem.hpp"
#include "../Animations/Systems/BoneMeshSystem.hpp"
#include "../Animations/Systems/BoneSpatialSystem.hpp"
#include "../BoundingVolumes/Systems/AxisAlignedBoundingBoxSystem.hpp"
#include "../Cameras/Systems/CameraSystem.hpp"
#include "../Controllers/FlyCamController.hpp"
#include "../Devices/DeviceContext.hpp"
#include "../Editors/Components/Selected.hpp"
#include "../Engine/EngineState.hpp"
#include "../Frustums/Systems/FrustumSystem.hpp"
#include "../Graphics/GlobalSystem.hpp"
#include "../Graphics/Graphics.hpp"
#include "../Graphics/Systems/GpuStatsSystem.hpp"
#include "../Lights/Systems/DirectionalLightSystem.hpp"
#include "../Lights/Systems/LightPerspectiveSystem.hpp"
#include "../Lights/Editors/LightGizmoSystem.hpp"
#include "../Lights/Systems/LightSystem.hpp"
#include "../Lights/Systems/PointLightSystem.hpp"
#include "../Lights/Systems/SpotlightSystem.hpp"
#include "../Lines/Systems/LineSystem.hpp"
#include "../Loaders/AssimpLoader.hpp"
#include "../Materials/Systems/MaterialSystem.hpp"
#include "../Meshes/Systems/MeshShadowSystem.hpp"
#include "../Meshes/Systems/MeshSystem.hpp"
#include "../Nodes/Systems/NodeSystem.hpp"
#include "../Physics/Systems/PhysicsSystem.hpp"
#include "../Points/Systems/PointSystem.hpp"
#include "../Scenes/Renderers/SceneRenderer.hpp"
#include "../Scenes/Systems/SceneSystem.hpp"
#include "../Spatials/Systems/RelativeSpatialSystem.hpp"
#include "../Spatials/Systems/SpatialSystem.hpp"
#include "../Systems/IStorageSystem.hpp"
#include "../Textures/Systems/TextureSystem.hpp"
#include "../UserInterfaces/Renderers/UserInterfaceRenderer.hpp"
#include "../UserInterfaces/UserInterface.hpp"
#include "../Windows/Window.hpp"
#include "../Editors/EditorState.hpp"
#include "../Editors/MaterialLibrary.hpp"
#include "../Editors/Panels/AssetBrowserPanel.hpp"
#include "../Editors/Panels/DecalsPanel.hpp"
#include "../Editors/Panels/MaterialEditorPanel.hpp"
#include "../Editors/Panels/SkyboxPanel.hpp"
#include "../Editors/Panels/ToolPalette.hpp"
#include "../Editors/TextureAssetCache.hpp"
#include "../Game/Editors/PrefabPalette.hpp"
#include "../Game/Editors/ScenePalette.hpp"
#include "../Game/Prefabs/PrefabFactory.hpp"
#include "ApplicationState.hpp"
#include "Helpers.hpp"

namespace drk::Applications {
	class Root {
		public:
			Root(const Windows::Window &window,
				Engine::EngineState &engineState,
				const Devices::DeviceContext &deviceContext,
				Textures::Systems::TextureSystem &textureSystem,
				Materials::Systems::MaterialSystem &materialSystem,
				Meshes::Systems::MeshSystem &meshSystem,
				Meshes::Systems::MeshShadowSystem &meshShadowSystem,
				Spatials::Systems::SpatialSystem &spatialSystem,
				Spatials::Systems::RelativeSpatialSystem &relativeSpatialSystem,
				Nodes::Systems::NodeSystem &objectSystem,
				Cameras::Systems::CameraSystem &cameraSystem,
				Graphics::GlobalSystem &globalSystem,
				const Loaders::AssimpLoader &loader,
				Graphics::Graphics &graphics,
				Controllers::FlyCamController &flyCamController,
				UserInterfaces::UserInterface &userInterface,
				entt::registry &registry,
				UserInterfaces::Renderers::UserInterfaceRenderer &userInterfaceRenderer,
				Scenes::Renderers::SceneRenderer &sceneRenderer,
				Scenes::Systems::SceneSystem &sceneSystem,
				Points::Systems::PointSystem &pointSystem,
				BoundingVolumes::Systems::AxisAlignedBoundingBoxSystem &axisAlignedBoundingBoxSystem,
				Frustums::Systems::FrustumSystem &frustumSystem,
				Lines::Systems::LineSystem &lineSystem,
				Lights::Systems::LightSystem &lightSystem,
				Lights::Systems::PointLightSystem &pointLightSystem,
				Lights::Systems::DirectionalLightSystem &directionalLightSystem,
				Lights::Systems::SpotlightSystem &spotlightSystem,
				Lights::Systems::LightPerspectiveSystem &lightPerspectiveSystem,
				Animations::Systems::AnimationSystem &animationSystem,
				Animations::Systems::BoneMeshSystem &boneSystem,
				Animations::Systems::BoneSpatialSystem &boneSpatialSystem,
				Physics::Systems::PhysicsSystem &physicsSystem,
				Graphics::Systems::GpuStatsSystem &gpuStatsSystem
			);

		public:
			void onWindowSizeChanged(uint32_t width, uint32_t height);
			static void cursorPosCallback(GLFWwindow *window, double xpos, double ypos);
			void recreateSwapchain(vk::Extent2D windowExtent);
			void renderGui(ApplicationState &applicationState, std::optional<ImVec2> &sceneCursorPosition);
			void updateApplicationState(std::optional<Devices::Texture> &sceneTexture,
				vk::ResultValue<uint32_t> &swapchainImageAcquisitionResult,
				Engine::FrameState const *&frameStatePtr);
			void renderGizmoGui();
			// Viewport click-to-select: casts a ray from the camera through
			// the click point (sceneCursorPosition/sceneExtent locate and
			// size the Scene window's image, exactly as already computed in
			// renderGui()) and picks the closest Handle (sphere test) or
			// mesh (AABB test, resolved up to its root entity) it hits.
			// Skipped while ImGuizmo is already handling the click.
			void pickEntityGui(ImVec2 sceneCursorPosition, vk::Extent3D sceneExtent);
			// Viewport input for the non-gizmo tools: TextureAlign (drag =
			// slide the selected part's texture, Alt-drag = rotate it, scroll
			// = zoom) and PlaceDecal (click = stamp the armed decal at the
			// raycast hit).
			void handleViewportTools(ImVec2 sceneCursorPosition, vk::Extent3D sceneExtent);
			void renderEntities();
			void renderEntity(const entt::entity entity);
			void renderProperties(entt::entity entity);
			void renderAnimations();
			void renderSystemInfos();
			void renderStorageBuffers();
			void renderGpuStatsOverlay();
			void run();

			// Copies the scene render target into a PNG (used by the
			// DRK_SCREENSHOT test hook - the sanctioned way to verify
			// rendering without a human looking at the window).
			void writeSceneScreenshot(const Devices::Texture &sceneTexture, const char *path);

			ApplicationState applicationState = {
				.fileBrowser = ImGui::FileBrowser(0, "d:")
			};

		protected:
			// Lays out Entities/Properties/Prefabs/Scenes/Scene/debug panels
			// into a sensible default split - only when dockspaceId's node is
			// still empty (a truly fresh session, or imgui.ini didn't have
			// it), so a user's own rearrangement persists across relaunches
			// same as any other ImGui docking layout.
			void buildDefaultDockLayout(ImGuiID dockspaceId, ImVec2 viewportSize);

			Physics::Systems::PhysicsSystem &physicsSystem;
			Graphics::Systems::GpuStatsSystem &gpuStatsSystem;
			std::unique_ptr<Game::Editors::PrefabPalette> prefabPalette;
			std::unique_ptr<Game::Editors::ScenePalette> scenePalette;
			// Editor tool state + panels (constructed in the ctor body - they
			// reference editorState/textureAssetCache, so member-init-list
			// ordering would be fragile).
			drk::Editors::EditorState editorState;
			std::unique_ptr<drk::Editors::TextureAssetCache> textureAssetCache;
			std::unique_ptr<drk::Editors::MaterialLibrary> materialLibrary;
			std::unique_ptr<drk::Editors::Panels::ToolPalette> toolPalette;
			std::unique_ptr<drk::Editors::Panels::AssetBrowserPanel> assetBrowserPanel;
			std::unique_ptr<drk::Editors::Panels::MaterialEditorPanel> materialEditorPanel;
			std::unique_ptr<drk::Editors::Panels::SkyboxPanel> skyboxPanel;
			std::unique_ptr<drk::Editors::Panels::DecalsPanel> decalsPanel;
			// Bootstrap-only, for the default new-session floor placed in
			// run() - PrefabPalette/ScenePalette each own their own private
			// instance the same way (self-contained ownership, not shared).
			Game::Prefabs::PrefabFactory defaultScenePrefabFactory;
			std::unique_ptr<Lights::Editors::LightGizmoSystem> lightGizmoSystem;
			const Windows::Window &window;
			Engine::EngineState &engineState;
			const Devices::DeviceContext &deviceContext;
			Textures::Systems::TextureSystem &textureSystem;
			Materials::Systems::MaterialSystem &materialSystem;
			Meshes::Systems::MeshSystem &meshSystem;
			Meshes::Systems::MeshShadowSystem &meshShadowSystem;
			Spatials::Systems::SpatialSystem &spatialSystem;
			Spatials::Systems::RelativeSpatialSystem &relativeSpatialSystem;
			Nodes::Systems::NodeSystem &objectSystem;
			Cameras::Systems::CameraSystem &cameraSystem;
			Graphics::GlobalSystem &globalSystem;
			const Loaders::AssimpLoader &loader;
			Graphics::Graphics &graphics;
			Controllers::FlyCamController &flyCamController;
			UserInterfaces::UserInterface &userInterface;
			entt::registry &registry;
			UserInterfaces::Renderers::UserInterfaceRenderer &userInterfaceRenderer;
			Scenes::Renderers::SceneRenderer &sceneRenderer;
			Scenes::Systems::SceneSystem &sceneSystem;
			Points::Systems::PointSystem &pointSystem;
			BoundingVolumes::Systems::AxisAlignedBoundingBoxSystem &axisAlignedBoundingBoxSystem;
			Frustums::Systems::FrustumSystem &frustumSystem;
			Lines::Systems::LineSystem &lineSystem;
			Lights::Systems::LightSystem &lightSystem;
			Lights::Systems::PointLightSystem &pointLightSystem;
			Lights::Systems::DirectionalLightSystem &directionalLightSystem;
			Lights::Systems::SpotlightSystem &spotlightSystem;
			Lights::Systems::LightPerspectiveSystem &lightPerspectiveSystem;
			Animations::Systems::AnimationSystem &animationSystem;
			Animations::Systems::BoneMeshSystem &boneSystem;
			Animations::Systems::BoneSpatialSystem &boneSpatialSystem;
			std::binary_semaphore mainToWorkflow{0};
			std::binary_semaphore workflowToMain{0};
			std::binary_semaphore glfwTaskflowToMainSemaphore{0};
			std::binary_semaphore glfwmainToTaskflowSemaphore{0};

			entt::entity selectedEntity = entt::null;
			// Entities panel: when false (default), renderEntity() skips
			// descending into children that are purely internal gizmo
			// geometry (Lines::Components::Line) to keep the tree readable
			// for level authoring; toggled via a checkbox in renderEntities().
			bool showInternalEntities = false;
			bool shouldRecreateSwapchain = false;
			vk::Extent2D windowExtent;
	};
} // namespace drk::Applications
