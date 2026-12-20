#define GLM_ENABLE_EXPERIMENTAL
#include "Root.hpp"

#include <ImGuizmo.h>
#include <imgui.h>
#include <imgui_impl_vulkan.h>
#include <imgui_internal.h>

#include <algorithm>
#include <chrono>
#include <entt/entt.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/quaternion.hpp>
#include <limits>
#include <stack>
#include <taskflow/taskflow.hpp>
#include <tuple>

#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../Common/Components/Name.hpp"
#include "../Editors/Components/Handle.hpp"
#include "../Editors/MaterialTools.hpp"
#include "../Editors/ViewportRaycast.hpp"
#include "../Game/Components/PrefabKeys.hpp"
#include "../Graphics/SynchronizationState.hpp"
#include "../ImGui/imgui_impl_nested.h"
#include "../Lights/Components/LightPerspective.hpp"
#include "../Lights/Components/LightPerspectiveCollection.hpp"
#include "../Lights/Models/Spotlight.hpp"
#include "../Engine/ComponentStorageWarmup.hpp"
#include "../Game/Components/PrefabInstance.hpp"
#include "../Game/Levels/LevelSerializer.hpp"
#include "../Game/Levels/SceneSerializer.hpp"
#include "../Nodes/Components/NodeMesh.hpp"
#include "../Skyboxes/SkyboxLoader.hpp"
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>

#undef near
#undef far

namespace {
	// 45 degrees below the horizon (equal Y/Z magnitude), tilted toward -Z -
	// shared between the default new-session sun (Root::run()) and the "Add >
	// Light > Directional" menu item so a manually-added directional light
	// starts out matching the default scene's look.
	constexpr glm::vec3 defaultSunDirection{ 0.0f, -1.0f, -1.0f };
	constexpr glm::vec3 defaultSunColor{ 1.9f, 1.75f, 1.5f };
	// Directional lighting itself doesn't care about position, but the
	// entity's Spatial position is where its gizmo (and the transform
	// handle) actually draws - leaving it at the origin puts it inside the
	// default floor, indistinguishable from every other thing sitting there.
	constexpr glm::vec3 defaultSunPosition{ 2.0f, 2.0f, 2.0f };
}  // namespace

namespace drk::Applications {

	Root::Root(const Windows::Window &window,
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
		Graphics::Systems::GpuStatsSystem &gpuStatsSystem)
		: window(window)
		, engineState(engineState)
		, deviceContext(deviceContext)
		, registry(registry)
		, textureSystem(textureSystem)
		, materialSystem(materialSystem)
		, meshSystem(meshSystem)
		, meshShadowSystem(meshShadowSystem)
		, spatialSystem(spatialSystem)
		, relativeSpatialSystem(relativeSpatialSystem)
		, objectSystem(objectSystem)
		, cameraSystem(cameraSystem)
		, globalSystem(globalSystem)
		, loader(loader)
		, graphics(graphics)
		, flyCamController(flyCamController)
		, userInterface(userInterface)
		, userInterfaceRenderer(userInterfaceRenderer)
		, sceneRenderer(sceneRenderer)
		, sceneSystem(sceneSystem)
		, pointSystem(pointSystem)
		, axisAlignedBoundingBoxSystem(axisAlignedBoundingBoxSystem)
		, frustumSystem(frustumSystem)
		, lineSystem(lineSystem)
		, lightSystem(lightSystem)
		, pointLightSystem(pointLightSystem)
		, directionalLightSystem(directionalLightSystem)
		, spotlightSystem(spotlightSystem)
		, lightPerspectiveSystem(lightPerspectiveSystem)
		, animationSystem(animationSystem)
		, boneSystem(boneSystem)
		, boneSpatialSystem(boneSpatialSystem)
		, physicsSystem(physicsSystem)
		, gpuStatsSystem(gpuStatsSystem)
		, prefabPalette(std::make_unique<Game::Editors::PrefabPalette>(registry, engineState))
		, scenePalette(std::make_unique<Game::Editors::ScenePalette>(registry, engineState))
		, defaultScenePrefabFactory(registry)
		, lightGizmoSystem(std::make_unique<Lights::Editors::LightGizmoSystem>(registry)) {
		const auto &glfwWindow = window.GetWindow();
		glfwSetCursorPosCallback(glfwWindow, Root::cursorPosCallback);
		glfwSetWindowUserPointer(glfwWindow, this);
		glfwSetWindowSizeCallback(glfwWindow,
			[](GLFWwindow *window, int width, int height) {
				auto application = reinterpret_cast<Root*>(glfwGetWindowUserPointer(window));
				application->onWindowSizeChanged(width, height);
			});
		glfwMakeContextCurrent(glfwWindow);

		// Editor tool state + panels. Constructed here (not the member init
		// list) because they reference other members (editorState,
		// textureAssetCache) - body construction makes the ordering explicit.
		drk::Editors::MaterialTools::install(registry);
		textureAssetCache = std::make_unique<drk::Editors::TextureAssetCache>(registry, engineState);
		materialLibrary = std::make_unique<drk::Editors::MaterialLibrary>(registry, "../../../assets/materials");
		toolPalette = std::make_unique<drk::Editors::Panels::ToolPalette>(editorState);
		assetBrowserPanel = std::make_unique<drk::Editors::Panels::AssetBrowserPanel>(
			registry, loader, *textureAssetCache, [this]() { scenePalette->invalidateAssetList(); },
			[this](const std::string &assetDirectory) { scenePalette->placeWithRememberedScale(assetDirectory); });
		materialEditorPanel = std::make_unique<drk::Editors::Panels::MaterialEditorPanel>(
			registry, engineState, editorState, *textureAssetCache, *materialLibrary);
		skyboxPanel = std::make_unique<drk::Editors::Panels::SkyboxPanel>(deviceContext, sceneRenderer);
		decalsPanel = std::make_unique<drk::Editors::Panels::DecalsPanel>(editorState, *textureAssetCache);
	}

	void Root::onWindowSizeChanged(uint32_t width, uint32_t height) {
		while (width == 0 || height == 0) {
			glfwGetFramebufferSize(window.GetWindow(), reinterpret_cast<int*>(&width), reinterpret_cast<int*>(&height));
			glfwWaitEvents();
		}
		if (windowExtent.width != width || windowExtent.height != height) {
			windowExtent.width = width;
			windowExtent.height = height;
			shouldRecreateSwapchain = true;
		}
	}

	void Root::cursorPosCallback(GLFWwindow *window, double xpos, double ypos) {
		auto application = reinterpret_cast<Root*>(glfwGetWindowUserPointer(window));
		if (application->userInterface.IsExplorationMode()) {
			application->flyCamController.OnCursorPositionEvent(xpos, ypos);
		}
	}

	void Root::recreateSwapchain(vk::Extent2D windowExtent) {
		graphics.RecreateSwapchain(windowExtent);
		const auto swapchain = graphics.GetSwapchain();
		userInterfaceRenderer.SetTargetImageViews(
		{.extent = swapchain.extent, .format = swapchain.imageFormat}, swapchain.imageViews);
		shouldRecreateSwapchain = false;
	}

	void Root::renderGui(ApplicationState &applicationState, std::optional<ImVec2> &sceneCursorPosition) {
		ImGui_ImplGlfw_NewFrame();
		ImGui_ImplVulkan_NewFrame();
		auto mainViewport = ImGui::GetMainViewport();
		auto mainViewportSize = mainViewport->Size;
		ImGui::SetNextWindowSize(mainViewportSize, ImGuiCond_FirstUseEver);
		ImGui::NewFrame();
		ImGuizmo::BeginFrame();

		auto io = ImGui::GetIO();
		io.MouseDrawCursor = false;
		io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;

		if (userInterface.IsExplorationMode()) {
			io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange;
		}
		if (true || userInterface.IsVisible()) {
			auto open = true;

			const ImGuiID dockspaceId = ImGui::GetID("MainDockspace");
			ImGui::DockSpaceOverViewport(dockspaceId);
			// Must run after DockSpaceOverViewport - every other dockable
			// panel (Entities/Properties/Prefabs/Scenes/...) is drawn
			// after the dockspace exists this frame; drawing this one
			// before it (as originally written) left it undockable even
			// though its window flags were otherwise correct.
			renderGpuStatsOverlay();
			buildDefaultDockLayout(dockspaceId, mainViewportSize);
			if (ImGui::BeginMainMenuBar()) {
				if (ImGui::BeginMenu("File")) {
					if (ImGui::MenuItem("Open", "ctrl + o")) {
						applicationState.fileBrowser.Open();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Add")) {
					if (ImGui::BeginMenu("Light")) {
						if (ImGui::MenuItem("Spot")) {
							auto spotlightEntity = spotlightSystem.createSpotlight();
							selectedEntity = spotlightEntity;
						}
						if (ImGui::MenuItem("Point")) {
							auto pointLightEntity = pointLightSystem.createPointLight();
							selectedEntity = pointLightEntity;
						}
						if (ImGui::MenuItem("Directional")) {
							auto directionalLightEntity = directionalLightSystem.createDirectionalLight(
								defaultSunDirection, defaultSunColor, defaultSunPosition);
							selectedEntity = directionalLightEntity;
						}

						ImGui::EndMenu();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Render")) {
					if (ImGui::BeginMenu("Mesh")) {
						if (ImGui::MenuItem("Material")) {
							globalSystem.setRenderStyle(1 << 4);
						}
						if (ImGui::MenuItem("UVs")) {
							globalSystem.setRenderStyle(1 << 3);
						}
						ImGui::EndMenu();
					}
					if (ImGui::BeginMenu("Texture")) {
						if (ImGui::MenuItem("Normal")) {
							globalSystem.setRenderStyle(1 << 2);
						}
						if (ImGui::MenuItem("Albedo")) {
							globalSystem.setRenderStyle(1 << 1);
						}
						if (ImGui::MenuItem("PBR")) {
							globalSystem.setRenderStyle(0);
						}

						ImGui::EndMenu();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("About")) {
					applicationState.isDemoWindowOpen = ImGui::MenuItem("Show demo window", "ctrl + d");
					ImGui::EndMenu();
				}
				ImGui::EndMainMenuBar();
			}
			if (applicationState.isDemoWindowOpen)
				ImGui::ShowDemoWindow(&applicationState.isDemoWindowOpen);
			auto windowExtent = window.GetExtent();
			ImGui::SetNextWindowSize(ImVec2(static_cast<float>(windowExtent.width),
				static_cast<float>(windowExtent.height) - ImGui::GetTextLineHeightWithSpacing()),
				ImGuiCond_FirstUseEver);
			ImGui::Begin("Scene", &open);
			auto contentRegionAvailable = ImGui::GetContentRegionAvail();
			sceneCursorPosition = ImGui::GetCursorScreenPos();

			applicationState.actualExtent.width = contentRegionAvailable.x;
			applicationState.actualExtent.height = contentRegionAvailable.y;
			if (applicationState.sceneTextureImageDescriptorSet.has_value()) {
				ImGui::Image((ImTextureID)(void*)applicationState.sceneTextureImageDescriptorSet.value(), {
					static_cast<float>(applicationState.actualExtent.width),
					static_cast<float>(applicationState.actualExtent.height)
				},
				{0.0f, 0.0f}, {
					(float)applicationState.actualExtent.width / applicationState.sceneExtent.width,
					(float)applicationState.actualExtent.height / applicationState.sceneExtent.height
				});

				ImGuizmo::SetRect(sceneCursorPosition.value().x,
					sceneCursorPosition.value().y,
					sceneRenderer.getUserExtent().width,
					sceneRenderer.getUserExtent().height);

				ImGuizmo::SetDrawlist();
				renderGizmoGui();
				pickEntityGui(sceneCursorPosition.value(), applicationState.actualExtent);
				handleViewportTools(sceneCursorPosition.value(), applicationState.actualExtent);
			}

			ImGui::End();
			ImGui::Begin("Entities");
			renderEntities();
			ImGui::End();

			renderProperties(selectedEntity);
			renderStorageBuffers();
			renderAnimations();
			renderSystemInfos();
			prefabPalette->render();
			scenePalette->render();
			toolPalette->render();
			assetBrowserPanel->render();
			materialEditorPanel->render(selectedEntity);
			skyboxPanel->render();
			decalsPanel->render();
			lightGizmoSystem->update();
			applicationState.fileBrowser.Display();
			if (applicationState.fileBrowser.HasSelected()) {
				auto loadResult = loader.Load(applicationState.fileBrowser.GetSelected(), registry);
				applicationState.loadResults.emplace_back(std::move(loadResult));
				applicationState.fileBrowser.ClearSelected();
			}
		}
		ImGui::EndFrame();
	}

	void Root::updateApplicationState(std::optional<Devices::Texture> &sceneTexture,
		vk::ResultValue<uint32_t> &swapchainImageAcquisitionResult,
		Engine::FrameState const *&frameStatePtr) {
		auto newTime = std::chrono::high_resolution_clock::now();
		applicationState.frameTime =
			std::chrono::duration<float, std::chrono::seconds::period>(newTime - applicationState.currentTime).count();
		applicationState.currentTime = newTime;
		gpuStatsSystem.update(applicationState.frameTime);
		// Alt is the texture-alignment tool's rotate modifier - don't let the
		// same press also flip fly-cam mode.
		userInterface.suppressExplorationToggle = editorState.tool == drk::Editors::EditorTool::TextureAlign;
		userInterface.HandleKeyboardEvents();
		if (userInterface.IsExplorationMode()) {
			flyCamController.HandleKeyboardEvents();
		}

		auto imGuiMousePosition = ImGui::GetMousePos();
		glm::vec2 mousePosition{imGuiMousePosition.x, imGuiMousePosition.y};
		if (!userInterface.IsExplorationMode()) {
			cursorPosCallback(window.GetWindow(), mousePosition.x, mousePosition.y);
		}

		frameStatePtr = &engineState.getCurrentFrameState();

		const auto &fence = frameStatePtr->fence;
		const auto &waitForFenceResult = deviceContext.device.waitForFences(1, &fence, VK_TRUE, UINT64_MAX);
		const auto &resetFenceResult = deviceContext.device.resetFences(1, &fence);
		if (!shouldRecreateSwapchain)
			swapchainImageAcquisitionResult = graphics.AcquireSwapchainImageIndex();

		if (shouldRecreateSwapchain || swapchainImageAcquisitionResult.result == vk::Result::eSuboptimalKHR || swapchainImageAcquisitionResult.result == vk::Result::eErrorOutOfDateKHR) {
			recreateSwapchain(windowExtent);
			swapchainImageAcquisitionResult = graphics.AcquireSwapchainImageIndex();
		}

		if (applicationState.sceneExtent.width != applicationState.actualExtent.width || applicationState.sceneExtent.height != applicationState.actualExtent.height) {
			if ((applicationState.sceneExtent.width < applicationState.actualExtent.width && applicationState.actualExtent.width < INT_MAX) || (applicationState.sceneExtent.height < applicationState.actualExtent.height && applicationState.actualExtent.height < INT_MAX)) {
				if (applicationState.sceneTextureImageDescriptorSet.has_value())
					ImGui_ImplVulkan_RemoveTexture(applicationState.sceneTextureImageDescriptorSet.value());
				if (sceneTexture.has_value())
					deviceContext.destroyTexture(sceneTexture.value());
				sceneTexture = Scenes::Renderers::SceneRenderer::BuildSceneRenderTargetTexture(
						deviceContext, {applicationState.actualExtent.width, applicationState.actualExtent.height, 1});
				applicationState.sceneTextureImageDescriptorSet =
					(vk::DescriptorSet)ImGui_ImplVulkan_AddTexture((VkSampler)engineState.GetDefaultTextureSampler(),
					(VkImageView)sceneTexture->imageView,
					static_cast<VkImageLayout>(vk::ImageLayout::eShaderReadOnlyOptimal));

				sceneRenderer.setTargetImageViews( {
					applicationState.actualExtent,
					vk::Format::eR8G8B8A8Srgb,
				},
				{sceneTexture->imageView});
				applicationState.sceneExtent =
					vk::Extent3D{applicationState.actualExtent.width, applicationState.actualExtent.height, 1};
			} else if (sceneRenderer.getUserExtent() != applicationState.actualExtent) {
				sceneRenderer.setTargetExtent(applicationState.actualExtent);
			}
		}
	}

	void Root::renderGizmoGui() {
		// The non-gizmo tools own viewport input entirely (see
		// handleViewportTools) - drawing a gizmo under them would swallow
		// their drags.
		if (editorState.tool == drk::Editors::EditorTool::TextureAlign ||
			editorState.tool == drk::Editors::EditorTool::PlaceDecal)
			return;

		const auto &camera = registry.get<Cameras::Components::Camera>(engineState.cameraEntity);
		auto perspective = camera.perspective;
		perspective[1][1] *= -1.0f;

		// Snap values for ImGuizmo: per-axis translate steps, one rotate step
		// in degrees, one scale step - selected per operation below.
		float snapValues[3] = { editorState.translateSnap, editorState.translateSnap, editorState.translateSnap };
		const auto snapFor = [&](ImGuizmo::OPERATION operation) -> const float * {
			if (!editorState.snapEnabled)
				return nullptr;
			if (operation == ImGuizmo::ROTATE)
				snapValues[0] = snapValues[1] = snapValues[2] = editorState.rotateSnapDegrees;
			else if (operation == ImGuizmo::SCALE)
				snapValues[0] = snapValues[1] = snapValues[2] = editorState.scaleSnap;
			else
				snapValues[0] = snapValues[1] = snapValues[2] = editorState.translateSnap;
			return snapValues;
		};

		// The Tools panel's Move/Rotate/Scale selection constrains the
		// fallback gizmo; Select/Universal keep the full widget.
		ImGuizmo::OPERATION toolOperation = ImGuizmo::OPERATION::UNIVERSAL;
		switch (editorState.tool) {
			case drk::Editors::EditorTool::Move: toolOperation = ImGuizmo::TRANSLATE; break;
			case drk::Editors::EditorTool::Rotate: toolOperation = ImGuizmo::ROTATE; break;
			case drk::Editors::EditorTool::Scale: toolOperation = ImGuizmo::SCALE; break;
			default: break;
		}

		/*ImGuizmo::DrawGrid(
		    glm::value_ptr(camera.view), glm::value_ptr(perspective), glm::value_ptr(glm::identity<glm::mat4>()), 100.f);*/

		// glm::decompose() is numerically fragile at small scale (confirmed:
		// it degenerates to garbage within 1-2 frames at scale ~0.004, which
		// an imported model's root legitimately needs - e.g. the
		// arachnotron, ~438 units tall in its raw asset, scaled down to
		// ~1.75m). Extract scale directly as each column's length (well-
		// conditioned for any non-zero magnitude), normalize to get a pure
		// rotation matrix, and read translation straight off the matrix -
		// sidesteps whatever internal instability glm::decompose has
		// entirely. Shared by both passes below.
		const auto decompose = [](const glm::mat4 &model) {
			const glm::vec3 basisX(model[0]);
			const glm::vec3 basisY(model[1]);
			const glm::vec3 basisZ(model[2]);
			const glm::vec3 scale(glm::length(basisX), glm::length(basisY), glm::length(basisZ));
			const glm::mat3 rotationMatrix(basisX / scale.x, basisY / scale.y, basisZ / scale.z);
			return std::make_tuple(glm::vec3(model[3]), glm::quat_cast(rotationMatrix), scale);
		};

		// Handle-driven entities: the operation and any entity-specific
		// follow-up action both live on the Handle component itself (see
		// Editors/Components/Handle.hpp) instead of branching on component
		// type here - a new interactive behavior adds a Handle at creation
		// time rather than growing this function.
		registry
			.view<Spatials::Components::Spatial<Spatials::Components::Relative>, Editors::Components::Handle,
				drk::Editors::Components::Selected>()
			.each([&](entt::entity handleEntity,
					  Spatials::Components::Spatial<Spatials::Components::Relative> &relativeSpatial,
					  Editors::Components::Handle &handle) {
				if (!ImGuizmo::Manipulate(glm::value_ptr(camera.view), glm::value_ptr(perspective), handle.operation,
						ImGuizmo::WORLD, glm::value_ptr(relativeSpatial.model), nullptr, snapFor(handle.operation)))
					return;

				auto [translation, rotation, scale] = decompose(relativeSpatial.model);

				// The one behavior not yet folded into a Handle's `apply`
				// (see SpotlightSystem.hpp) - it needs the manipulated
				// scale *ratio*, which apply's (registry, handleEntity,
				// handledEntity) signature doesn't carry. A spotlight has
				// no mesh for Spatial.scale to mean anything, so the same
				// uniform-scale drag is reinterpreted as cone-radius
				// control instead, and the entity's own scale is pinned
				// back to 1 so next frame's gizmo baseline stays
				// meaningful.
				if (auto *spotlight = registry.try_get<Lights::Components::Spotlight>(handleEntity)) {
					constexpr float minAngle = glm::radians(1.0f);
					constexpr float maxAngle = glm::radians(85.0f);
					const float ratio = scale.x;
					spotlight->outerConeAngle = glm::clamp(spotlight->outerConeAngle * ratio, minAngle, maxAngle);
					spotlight->innerConeAngle =
						glm::clamp(spotlight->innerConeAngle * ratio, minAngle, spotlight->outerConeAngle);
					if (auto *lightPerspective = registry.try_get<Lights::Components::LightPerspective>(handleEntity))
						lightPerspective->verticalFov = 2.0f * spotlight->outerConeAngle;
					scale = glm::vec3(1.0f);
					// Models::Spotlight only re-syncs to the GPU when this is
					// (re-)marked - StorageSystem::store() only emplaces it
					// once, the first time the entity gets a store slot, so
					// without this the cone visibly resizes in the editor's
					// own gizmo but the actual rendered light silently keeps
					// its original falloff.
					registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Spotlight>>(
						handleEntity, engineState.getFrameCount());
				}

				relativeSpatial.position = glm::vec4(translation, 1);
				relativeSpatial.rotation = rotation;
				relativeSpatial.scale = glm::vec4(scale, 0);
				relativeSpatial.model = glm::translate(glm::identity<glm::mat4>(), translation) *
					glm::toMat4(rotation) * glm::scale(glm::identity<glm::mat4>(), scale);
				Spatials::Systems::SpatialSystem::makeDirty(registry, handleEntity);

				if (handle.apply)
					handle.apply(registry, handleEntity, handle.handledEntity);
			});

		// Fallback for anything selectable without an opted-in Handle
		// (prefabs, the arachnotron, ...) - the exact translate+rotate+
		// uniform-scale widget every selectable entity had before Handles
		// existed.
		registry
			.view<Spatials::Components::Spatial<Spatials::Components::Relative>, drk::Editors::Components::Selected>(
				entt::exclude<Editors::Components::Handle>)
			.each([&](entt::entity selectedEntity, Spatials::Components::Spatial<Spatials::Components::Relative> &relativeSpatial) {
				if (!ImGuizmo::Manipulate(glm::value_ptr(camera.view), glm::value_ptr(perspective), toolOperation,
						ImGuizmo::WORLD, glm::value_ptr(relativeSpatial.model), nullptr, snapFor(toolOperation)))
					return;

				auto [translation, rotation, scale] = decompose(relativeSpatial.model);
				relativeSpatial.position = glm::vec4(translation, 1);
				relativeSpatial.rotation = rotation;
				relativeSpatial.scale = glm::vec4(scale, 0);
				relativeSpatial.model = glm::translate(glm::identity<glm::mat4>(), translation) *
					glm::toMat4(rotation) * glm::scale(glm::identity<glm::mat4>(), scale);
				Spatials::Systems::SpatialSystem::makeDirty(registry, selectedEntity);
			});
	}

	void Root::pickEntityGui(ImVec2 sceneCursorPosition, vk::Extent3D sceneExtent) {
		// TextureAlign/PlaceDecal own viewport clicks (handleViewportTools) -
		// re-picking under them would yank the selection mid-gesture.
		if (editorState.tool == drk::Editors::EditorTool::TextureAlign ||
			editorState.tool == drk::Editors::EditorTool::PlaceDecal)
			return;
		if (!ImGui::IsWindowHovered() || !ImGui::IsMouseClicked(ImGuiMouseButton_Left))
			return;
		// Let the gizmo have first refusal on this click - a drag that
		// starts on a handle shouldn't also re-pick underneath it.
		if (ImGuizmo::IsOver() || ImGuizmo::IsUsing())
			return;

		const auto mousePosition = ImGui::GetMousePos();
		const float localX = mousePosition.x - sceneCursorPosition.x;
		const float localY = mousePosition.y - sceneCursorPosition.y;
		if (localX < 0.0f || localY < 0.0f || localX > static_cast<float>(sceneExtent.width) ||
			localY > static_cast<float>(sceneExtent.height))
			return;

		const auto ray = drk::Editors::ViewportRaycast::buildCameraRay(registry, engineState.cameraEntity, localX,
			localY, static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height));

		entt::entity bestEntity = entt::null;
		float bestDistance = std::numeric_limits<float>::max();

		// Handles: fixed-radius ray-sphere test - simple and good enough for
		// a first working picker; making the radius constant in screen
		// space (so distant handles aren't harder to click) is a natural
		// follow-up, not needed here.
		constexpr float handleRadius = 0.25f;
		registry.view<Spatials::Components::Spatial<Spatials::Components::Absolute>, Editors::Components::Handle>().each(
			[&](entt::entity handleEntity, const Spatials::Components::Spatial<Spatials::Components::Absolute> &spatial,
				const Editors::Components::Handle &) {
				const glm::vec3 center(spatial.position);
				const glm::vec3 originToCenter = ray.origin - center;
				const float b = glm::dot(originToCenter, ray.direction);
				const float c = glm::dot(originToCenter, originToCenter) - handleRadius * handleRadius;
				const float discriminant = b * b - c;
				if (discriminant < 0.0f)
					return;
				const float distance = -b - std::sqrt(discriminant);
				if (distance > 0.0f && distance < bestDistance) {
					bestDistance = distance;
					bestEntity = handleEntity;
				}
			});

		// Meshes: shared ray-AABB raycast (same helper the decal tool uses),
		// resolved to the part's root; the hit part itself feeds the
		// Material panel.
		const auto hit = drk::Editors::ViewportRaycast::raycastMeshes(registry, ray);
		if (hit && hit->distance < bestDistance) {
			bestDistance = hit->distance;
			bestEntity = hit->rootEntity;
			editorState.editedNodeMeshEntity = hit->nodeMeshEntity;
		}

		if (bestEntity != entt::null) {
			selectedEntity = bestEntity;
			registry.clear<drk::Editors::Components::Selected>();
			registry.emplace<drk::Editors::Components::Selected>(bestEntity);
		}
	}

	void Root::buildDefaultDockLayout(ImGuiID dockspaceId, ImVec2 viewportSize) {
		const auto *dockNode = ImGui::DockBuilderGetNode(dockspaceId);
		if (dockNode && !dockNode->IsEmpty())
			return;
		// mainViewportSize can still be (0,0) on the first frame or two
		// (read from ImGui::GetMainViewport() before that frame's own
		// NewFrame() has established display size) - DockBuilderSetNodeSize
		// asserts on a non-positive size, so just retry next frame; the node
		// stays empty until this actually runs.
		if (viewportSize.x <= 0.0f || viewportSize.y <= 0.0f)
			return;

		ImGui::DockBuilderRemoveNode(dockspaceId);
		ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodeSize(dockspaceId, viewportSize);

		ImGuiID center = dockspaceId;
		ImGuiID left, leftBottom, right, bottom, rightBottom;
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.16f, &left, &center);
		// Wide right column on purpose: the Material/Assets galleries are
		// preview grids meant for at-a-glance browsing.
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.32f, &right, &center);
		ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.25f, &bottom, &center);
		ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.5f, &rightBottom, &right);
		ImGui::DockBuilderSplitNode(left, ImGuiDir_Down, 0.35f, &leftBottom, &left);

		ImGui::DockBuilderDockWindow("Entities", left);
		ImGui::DockBuilderDockWindow("Tools", leftBottom);
		ImGui::DockBuilderDockWindow("Properties", right);
		ImGui::DockBuilderDockWindow("Material", right);
		ImGui::DockBuilderDockWindow("Prefabs", rightBottom);
		ImGui::DockBuilderDockWindow("Scenes", rightBottom);
		ImGui::DockBuilderDockWindow("Assets", rightBottom);
		ImGui::DockBuilderDockWindow("Skybox", rightBottom);
		ImGui::DockBuilderDockWindow("Decals", rightBottom);
		ImGui::DockBuilderDockWindow("System", bottom);
		ImGui::DockBuilderDockWindow("StorageBuffers", bottom);
		ImGui::DockBuilderDockWindow("Animations", bottom);
		ImGui::DockBuilderDockWindow("Scene", center);

		ImGui::DockBuilderFinish(dockspaceId);
	}

	void Root::run() {
		// Pulled back along the same 45-degree-down direction the default sun
		// uses, so the camera opens looking at the floor from a 3/4 overview
		// instead of the previous bare origin-facing default.
		const auto cameraFront = glm::normalize(defaultSunDirection);
		constexpr float cameraDistance = 10.0f;
		const glm::vec3 cameraPosition = -cameraFront * cameraDistance;
		// Camera.front/up must stay the canonical (0,0,-1)/(0,1,0) pair (same
		// as Application.cpp/Game.cpp's default cameras) - FlyCamController
		// never reads Camera.front, it assumes those canonical local axes and
		// drives both look direction and WASD/space movement purely from
		// Spatial.rotation's decomposed pitch/yaw/roll. Baking the 3/4-overview
		// tilt into Camera.front instead (as this used to do) desynced the two:
		// the view looked tilted from frame one while FlyCamController's own
		// pitch/yaw/roll state still started at (0,0,0), so any mouse-look the
		// user did to level the (already-tilted) view out fed a compensating
		// rotation into the *movement* axes too - e.g. pressing space ("up",
		// local +Y) drifted diagonally forward/up instead of moving straight
		// up. The tilt belongs in the initial Spatial.rotation instead.
		auto defaultCamera = cameraSystem.createCamera(
		glm::vec4(cameraPosition, 1.0f),
		glm::vec4(0.0f, 0.0f, -1.0f, 0.0f),
		glm::vec4{0.0f, 1.0f, 0.0f, 0.0f},
		glm::radians(65.0f),
		16.0f / 9.0f,
		0.1f,
		1000.0f
		);
		auto &defaultCameraRelativeSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(defaultCamera);
		defaultCameraRelativeSpatial.rotation = glm::rotation(glm::vec3(0.0f, 0.0f, -1.0f), cameraFront);

		flyCamController.Attach(defaultCamera);
		globalSystem.setCamera(defaultCamera);

		// Default new-session scene: a floor to stand a level on, a sun
		// matching the camera's overview angle, and a skybox - so a fresh
		// editor session isn't a black void. Additive/harmless: Floor is
		// placed through PrefabFactory::instantiate(), which unconditionally
		// tags its root with PrefabInstance (PrefabFactory.cpp), the exact
		// scope SceneSerializer/LevelSerializer's clear() already sweeps on
		// Load - so this content is correctly replaced the moment a real
		// scene is loaded, never left orphaned alongside it.
		defaultScenePrefabFactory.instantiate({
			.type = Game::PrefabKeys::Floor,
			.position = { 0.0f, -0.25f, 0.0f },
			.size = { 8.0f, 0.5f, 8.0f },
		});
		directionalLightSystem.createDirectionalLight(defaultSunDirection, defaultSunColor, defaultSunPosition);
		sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadCubemapCross(deviceContext, "../../../assets/skybox.png"));

		const auto swapchain = graphics.GetSwapchain();
		userInterfaceRenderer.SetTargetImageViews({
			.extent = {swapchain.extent.width, swapchain.extent.height, 1},
			.format = swapchain.imageFormat
		}, swapchain.imageViews);

		std::optional<ImVec2> sceneCursorPosition;
		std::optional<Devices::Texture> sceneTexture;
		glm::vec2 previousMousePosition{0, 0};

		auto windowExtent = window.GetExtent();

		applicationState.currentTime = std::chrono::high_resolution_clock::now();

		tf::Taskflow rootTaskflow("drk");
		vk::ResultValue<uint32_t> swapchainImageAcquisitionResult(vk::Result::eSuccess, 0);
		Engine::FrameState const *frameStatePtr = nullptr;

		const auto &textureUpload = rootTaskflow.emplace([&]() { textureSystem.UploadTextures(); }).name("Texture upload");
		const auto &meshUpload =
			rootTaskflow.emplace([&]() { meshSystem.uploadMeshes(); }).succeed(textureUpload).name("Mesh upload");
		const auto &skinnedMeshUpload =
			rootTaskflow.emplace([&]() { animationSystem.storeMeshes(); }).name("Skinned mesh upload").succeed(meshUpload);

		auto storeTaskflow = rootTaskflow
			.emplace(
				[&]() {
					// Single-threaded, before any parallel sibling task this
					// frame can first-touch an entt component pool - see
					// ComponentStorageWarmup.hpp for why this exists.
					Engine::warmUpComponentStorages(registry);
					for (const auto &storageSystem : drk::Systems::IStorageSystem::storageSystems) {
						storageSystem->store();
					}
				})
				.name("Store allocation")
				.succeed(skinnedMeshUpload)
				.succeed(textureUpload);
		auto globalSystemStoreUpdate =
			rootTaskflow.emplace([&]() { globalSystem.update(); }).succeed(storeTaskflow).name("Global system update");
		const auto &spatialSystemPropagation =
			rootTaskflow.emplace([&]() { spatialSystem.PropagateChanges(); }).name("Spatial systempass").succeed(storeTaskflow);

		const auto &animationUpdate = rootTaskflow.emplace([&]() { animationSystem.updateAnimations(applicationState.frameTime); })
			.name("Animation system pass")
			.precede(spatialSystemPropagation)
			.succeed(storeTaskflow);

		const auto &storeUpdateTask = rootTaskflow
			.emplace(
				[&](tf::Subflow &storeUpdateSubFlow) {
					for (const auto &storageSystem : drk::Systems::IStorageSystem::storageSystems) {
						storeUpdateSubFlow.emplace([&]() { storageSystem->updateStore(); })
						.name(fmt::format("{0} store update", typeid(storageSystem).name()));
					}
				})
				.succeed(storeTaskflow)
				.name("Store update");

		rootTaskflow.emplace([&]() { boneSpatialSystem.propagateChanges(); })
			.name("Bone spatial propagation")
			.succeed(spatialSystemPropagation)
			.precede(storeUpdateTask);

		const auto &cameraPass = rootTaskflow.emplace([&]() { cameraSystem.processDirtyItems(); })
			.name("Camera dirty processing")
			.succeed(spatialSystemPropagation)
			.precede(storeUpdateTask);

		const auto &lightPerspectiveUpdate = rootTaskflow.emplace([&]() { lightPerspectiveSystem.processDirtyItems(); })
			.name("Light perspective processing")
			.precede(storeUpdateTask);

		// Directional/point/spotlight processDirtyItems() all emplace onto the
		// SAME shared SynchronizationState<Models::LightPerspective> pool
		// (their light-perspective sub-entities feed one GPU model type) - entt
		// pools are not safe to insert into from two threads at once even for
		// different entities, so these three must run one after another rather
		// than as parallel siblings (they used to race here whenever more than
		// one kind of light was dirty the same frame).
		const auto &directionalPass = rootTaskflow.emplace([&]() { directionalLightSystem.processDirtyItems(); })
			.name("Directional light processing")
			.succeed(spatialSystemPropagation);

		const auto &pointPass = rootTaskflow.emplace([&]() { pointLightSystem.processDirtyItems(); })
			.name("Point light processing")
			.succeed(directionalPass);

		rootTaskflow.emplace([&]() { spotlightSystem.processDirtyItems(); })
			.name("Spotlight processing")
			.succeed(pointPass)
			.precede(lightPerspectiveUpdate);

		auto createSkinnedMeshInstanceTaskflow =
			rootTaskflow.emplace([&]() { animationSystem.createSkinnedMeshInstanceResources(engineState.getFrameIndex()); })
			.name("Create skinned mesh instance")
			.succeed(storeTaskflow);

		const auto emitDrawsTask = rootTaskflow.emplace([&]() {
			for (const auto &drawSystem : drk::Draws::Systems::IDrawSystem::drawSystems) {
				drawSystem->emitDraws();
			}
			}).succeed(spatialSystemPropagation).succeed(lightPerspectiveUpdate);

		auto dirtyDrawTaskflow = rootTaskflow.emplace([&]() { meshSystem.processDirtyDraws(); })
			.name("Mesh dirty draw processing")
			.succeed(emitDrawsTask);

		const auto &updateShadowDrawsTaskflow = rootTaskflow.emplace([&]() { sceneSystem.updateShadowDraws(); })
			.precede(storeUpdateTask)
			.succeed(emitDrawsTask)
			.name("Update shadow draws");

		const auto &updateDraws = rootTaskflow.emplace([&]() { sceneSystem.updateDraws(); })
			.precede(storeUpdateTask)
			.succeed(dirtyDrawTaskflow)
			.name("Update scene draws");

		auto updateSkinTaskflow = rootTaskflow.emplace([&]() { animationSystem.updateSkins(frameStatePtr->commandBuffer); })
			.name("Skin update")
			.succeed(skinnedMeshUpload)
			// createSkinnedMeshInstanceResources emplaces the range components
			// this task iterates; they must not run concurrently.
			.succeed(createSkinnedMeshInstanceTaskflow);

		tf::Executor executor;
		bool running = true;

		// --- Environment-variable test hooks -------------------------------
		// The project's sanctioned way to exercise editor features without
		// injecting input: each hook mimics exactly what the corresponding
		// panel click would do, a few frames in (after layout/uploads
		// settle), and DRK_SCREENSHOT captures the scene render target so
		// rendering can be verified from the resulting PNG. Zero cost when
		// the variables are unset.
		//   DRK_TEST_PLACE_MODEL=<assets dir>   place a model (Assets panel click)
		//   DRK_TEST_APPLY_MATERIAL=<lib dir>   apply a library material to the
		//                                       first placed prefab's part
		//   DRK_TEST_SKYBOX=<file>              apply a skybox (Skybox panel click)
		//   DRK_TEST_PLACE_DECAL=<png>          stamp a decal on the default floor
		//   DRK_TEST_SAVE_SCENE=<dir>           save the scene (frame 120)
		//   DRK_SCREENSHOT=<png path>           capture the viewport (frame 150)
		//   DRK_EXIT_AFTER=<frames>             close cleanly after N frames
		const char *testLoadLevelPath = std::getenv("DRK_TEST_LOAD_LEVEL");
		const char *testMaterialDirectory = std::getenv("DRK_TEST_APPLY_MATERIAL");
		const char *testModelDirectory = std::getenv("DRK_TEST_PLACE_MODEL");
		const char *testSkyboxPath = std::getenv("DRK_TEST_SKYBOX");
		const char *testDecalPath = std::getenv("DRK_TEST_PLACE_DECAL");
		const char *testSaveSceneDirectory = std::getenv("DRK_TEST_SAVE_SCENE");
		const char *screenshotPath = std::getenv("DRK_SCREENSHOT");
		const long exitAfterFrames = std::getenv("DRK_EXIT_AFTER") ? std::atol(std::getenv("DRK_EXIT_AFTER")) : 0;
		uint64_t frameNumber = 0;

		// test(registry) used to run here unconditionally - a leftover debug
		// helper (Helpers.hpp) that builds a redundant JPH triangle-mesh
		// collider for every NodeMeshCollection entity present at startup,
		// duplicating what PrefabFactory::addStaticBoxBody/PhysicsSystem
		// already do. It silently no-op'd for as long as a fresh editor
		// session started with an empty registry; now that run() seeds a
		// default floor before reaching this point, it crashes trying to
		// emplace a second Physics::Components::Body onto an entity that
		// already has one from the prefab's own collider. Removed rather
		// than guarded - the box-collider convention is the one actually in
		// use engine-wide, this was never it.

		while (running = !glfwWindowShouldClose(window.GetWindow())) {
			globalSystem.GlobalSynchronizationState.Reset();
			glfwPollEvents();
			flyCamController.Step(applicationState.frameTime);
			updateApplicationState(sceneTexture, swapchainImageAcquisitionResult, frameStatePtr);

			frameStatePtr->commandBuffer.reset();
			vk::CommandBufferBeginInfo commandBufferBeginInfo = {};
			const auto &result = frameStatePtr->commandBuffer.begin(&commandBufferBeginInfo);

			executor.run(rootTaskflow).wait();

			physicsSystem.addBodies(registry);
			physicsSystem.syncNodeToPhysics(registry);

			registry.clear<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Relative>>>();
			registry.clear<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Absolute>>>();

			sceneRenderer.render(0, frameStatePtr->commandBuffer);

			renderGui(applicationState, sceneCursorPosition);

			if (sceneTexture.has_value()) {
				Devices::Device::transitionLayout(frameStatePtr->commandBuffer,
					sceneTexture->image.image,
					sceneTexture->imageCreateInfo.format,
					vk::ImageLayout::eUndefined,
					vk::ImageLayout::eShaderReadOnlyOptimal,
					1);
			}

			userInterfaceRenderer.render(swapchainImageAcquisitionResult.value, frameStatePtr->commandBuffer);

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

			deviceContext.GraphicQueue.submit({submitInfo}, frameStatePtr->fence);

			vk::Result presentResult;
			try {
				presentResult = graphics.Present(swapchainImageAcquisitionResult.value);
			} catch (const vk::OutOfDateKHRError &e) {
				shouldRecreateSwapchain = true;
			}

			if (ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
				ImGui::UpdatePlatformWindows();
				ImGui::RenderPlatformWindowsDefault();
			}
			physicsSystem.stepPhysics(applicationState.frameTime);
			physicsSystem.syncPhysicsToNode(registry);

			engineState.incrementFrameIndex();

			frameNumber++;
			// Frame 30, ahead of the other hooks (60): a level's own prefabs
			// need to exist before anything targets "the first placed
			// prefab" etc. Clears the default new-session floor first so the
			// loaded level renders on a clean registry.
			if (frameNumber == 30 && testLoadLevelPath) {
				Game::Levels::LevelSerializer::clear(registry);
				Game::Levels::LevelSerializer::load(registry, defaultScenePrefabFactory, testLoadLevelPath, false,
					materialLibrary.get(), &scenePalette->getDecalFactory());
				// DRK_TEST_CAMERA="x,y,z,dirx,diry,dirz": overrides the
				// default camera for the screenshot - a large level reads
				// better from a birds-eye overview than the default 3/4 start
				// position.
				if (const char *cameraSpec = std::getenv("DRK_TEST_CAMERA")) {
					float x, y, z, dx, dy, dz;
					if (std::sscanf(cameraSpec, "%f,%f,%f,%f,%f,%f", &x, &y, &z, &dx, &dy, &dz) == 6) {
						auto &cameraSpatial =
							registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(defaultCamera);
						cameraSpatial.position = glm::vec4(x, y, z, 1.0f);
						cameraSpatial.rotation = glm::rotation(glm::vec3(0.0f, 0.0f, -1.0f), glm::normalize(glm::vec3(dx, dy, dz)));
						Spatials::Systems::SpatialSystem::makeDirty(registry, defaultCamera);
					}
				}
			}
			if (frameNumber == 60) {
				if (testSkyboxPath)
					skyboxPanel->apply(testSkyboxPath);
				if (testModelDirectory)
					scenePalette->placeWithRememberedScale(testModelDirectory);
				if (testMaterialDirectory) {
					const auto materialEntity = materialLibrary->loadMaterial(testMaterialDirectory);
					if (materialEntity != entt::null) {
						for (auto prefabEntity : registry.view<Game::Components::PrefabInstance>()) {
							const auto parts = drk::Editors::MaterialTools::collectMeshParts(registry, prefabEntity);
							if (parts.empty())
								continue;
							drk::Editors::MaterialTools::setMaterialOverride(
								registry, engineState, parts.front(), materialEntity);
							editorState.editedNodeMeshEntity = parts.front();
							break;
						}
					}
				}
				if (testDecalPath)
					scenePalette->getDecalFactory().place(
						testDecalPath, { 1.0f, 0.0f, 1.0f }, { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f });
			}
			if (testSaveSceneDirectory && frameNumber == 120)
				Game::Levels::SceneSerializer::save(registry, testSaveSceneDirectory);
			if (screenshotPath && frameNumber == 150 && sceneTexture.has_value())
				writeSceneScreenshot(sceneTexture.value(), screenshotPath);
			if (exitAfterFrames > 0 && frameNumber >= static_cast<uint64_t>(exitAfterFrames))
				glfwSetWindowShouldClose(window.GetWindow(), GLFW_TRUE);
		}

		deviceContext.device.waitIdle();
		if (sceneTexture.has_value())
			deviceContext.destroyTexture(sceneTexture.value());
	}

	void Root::writeSceneScreenshot(const Devices::Texture &sceneTexture, const char *path) {
		// Drain the GPU so the last submitted frame's content is complete,
		// then copy the (eShaderReadOnlyOptimal) scene image to a host
		// buffer via a one-shot command buffer.
		deviceContext.device.waitIdle();
		const auto extent = sceneTexture.imageCreateInfo.extent;
		const vk::DeviceSize byteLength = static_cast<vk::DeviceSize>(extent.width) * extent.height * 4;

		VmaAllocationCreateInfo stagingAllocationCreateInfo{
			.flags = VmaAllocationCreateFlagBits::VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT,
			.usage = VmaMemoryUsage::VMA_MEMORY_USAGE_AUTO,
			.requiredFlags = (VkMemoryPropertyFlags)(vk::MemoryPropertyFlagBits::eHostVisible |
				vk::MemoryPropertyFlagBits::eHostCoherent),
		};
		const auto stagingBuffer = deviceContext.CreateBuffer(
			vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
			vk::BufferUsageFlagBits::eTransferDst,
			stagingAllocationCreateInfo,
			byteLength,
			"Screenshot.StagingBuffer");

		auto commandBuffer = Devices::Device::beginSingleTimeCommands(deviceContext.device, deviceContext.CommandPool);
		const auto barrier = [&](vk::ImageLayout oldLayout, vk::ImageLayout newLayout, vk::AccessFlags srcAccess,
							vk::AccessFlags dstAccess, vk::PipelineStageFlags srcStage, vk::PipelineStageFlags dstStage) {
			vk::ImageMemoryBarrier imageBarrier{
				.srcAccessMask = srcAccess,
				.dstAccessMask = dstAccess,
				.oldLayout = oldLayout,
				.newLayout = newLayout,
				.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.image = sceneTexture.image.image,
				.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 },
			};
			commandBuffer.pipelineBarrier(srcStage, dstStage, {}, {}, {}, { imageBarrier });
		};
		barrier(vk::ImageLayout::eShaderReadOnlyOptimal, vk::ImageLayout::eTransferSrcOptimal,
			vk::AccessFlagBits::eShaderRead, vk::AccessFlagBits::eTransferRead,
			vk::PipelineStageFlagBits::eFragmentShader, vk::PipelineStageFlagBits::eTransfer);
		vk::BufferImageCopy region{
			.imageSubresource = { vk::ImageAspectFlagBits::eColor, 0, 0, 1 },
			.imageExtent = extent,
		};
		commandBuffer.copyImageToBuffer(
			sceneTexture.image.image, vk::ImageLayout::eTransferSrcOptimal, stagingBuffer.buffer, 1, &region);
		barrier(vk::ImageLayout::eTransferSrcOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
			vk::AccessFlagBits::eTransferRead, vk::AccessFlagBits::eShaderRead,
			vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader);
		Devices::Device::endSingleTimeCommands(
			deviceContext.device, deviceContext.GraphicQueue, deviceContext.CommandPool, commandBuffer);

		unsigned char *pixels;
		Devices::Device::mapBuffer(deviceContext.Allocator, stagingBuffer, (void **)&pixels);
		stbi_write_png(path, static_cast<int>(extent.width), static_cast<int>(extent.height), 4, pixels,
			static_cast<int>(extent.width) * 4);
		Devices::Device::unmapBuffer(deviceContext.Allocator, stagingBuffer);
		deviceContext.DestroyBuffer(stagingBuffer);
		std::cout << "Screenshot written: " << path << std::endl;
	}

} // namespace drk::Applications
