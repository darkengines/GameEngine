#define NOMINMAX
#include <ImGuizmo.h>
#include "Root.hpp"

#include <cmath>
#include <functional>
#include <tuple>
#include <unordered_map>

#include "../Animations/Components/Animation.hpp"
#include "../Assets/Components/AnimationInstance.hpp"
#include "../Assets/Components/ModelInstance.hpp"
#include "../Cameras/Editors/CameraEditor.hpp"
#include "../Common/Components/Name.hpp"
#include "../Editors/Components/Selected.hpp"
#include "../Graphics/SynchronizationState.hpp"
#include "../ImGui/imgui_stdlib.h"
#include "../Editors/MaterialTools.hpp"
#include "../Editors/ViewportRaycast.hpp"
#include "../Lines/Components/Line.hpp"
#include "../Lights/Editors/LightEditor.hpp"
#include "../Lights/Models/Spotlight.hpp"
#include "../Materials/Components/Material.hpp"
#include "../Spatials/Components/SpatialEditor.hpp"

namespace drk::Applications {

	void Root::renderEntities() {
		// Root-only: renderEntity() already recurses into node->children
		// itself. Visiting every matching entity here (not just roots) used
		// to both flatten the tree (every bone of a skinned model showed up
		// as its own top-level line instead of nested under its instance
		// root) and cost O(every Node/Spatial/Light entity in the whole live
		// registry) per frame, regardless of how many tree nodes were
		// actually expanded - fine with a handful of prefabs, but a single
		// imported skinned model (e.g. the arachnotron: ~90 bone-instance
		// entities) made this the dominant per-frame cost and tanked the
		// framerate.
		ImGui::Checkbox("Show internal entities", &showInternalEntities);
		auto entities = registry.storage<entt::entity>().each();
		for (const auto entityTuple : entities) {
			const auto entity = std::get<0>(entityTuple);
			if (!registry.any_of<Nodes::Components::Node, Spatials::Components::Spatial<Spatials::Components::Relative>,
					Lights::Components::Light>(entity))
				continue;
			if (const auto *node = registry.try_get<Nodes::Components::Node>(entity); node && node->parent != entt::null)
				continue;
			renderEntity(entity);
		}
	}

	void Root::renderEntity(const entt::entity entity) {
		const auto& node = registry.try_get<Nodes::Components::Node>(entity);
		const auto& name = registry.try_get<Common::Components::Name>(entity);
		if (node && node->children.size() > 0) {
			auto isOpen = false;
			if (name) {
				isOpen = ImGui::TreeNode((void*)entity, fmt::format("{0}", name->name).c_str());
			} else {
				isOpen = ImGui::TreeNode((void*)entity, fmt::format("{0}", (int)entity).c_str());
			}
			if (ImGui::IsItemClicked()) {
				selectedEntity = entity;
				registry.clear<drk::Editors::Components::Selected>();
				registry.emplace_or_replace<drk::Editors::Components::Selected>(entity);
			}
			if (isOpen) {
				for (const auto& childEntity : node->children) {
					if (!showInternalEntities && registry.any_of<Lines::Components::Line>(childEntity)) continue;
					renderEntity(childEntity);
				}
				ImGui::TreePop();
			}
		} else {
			if (name) {
				ImGui::Text(fmt::format("{0}", name->name).c_str());
			} else {
				ImGui::Text(fmt::format("{0}", (int)entity).c_str());
			}
			if (ImGui::IsItemClicked()) {
				selectedEntity = entity;
				registry.clear<drk::Editors::Components::Selected>();
				registry.emplace_or_replace<drk::Editors::Components::Selected>(entity);
			}
		}
	}

	void Root::renderProperties(entt::entity entity) {
		ImGui::Begin("Properties");
		if (entity == entt::null || !registry.valid(entity)) {
			ImGui::TextUnformatted("Nothing selected.");
			ImGui::End();
			return;
		}

		// Editable name at the top - every selectable thing benefits.
		if (auto *name = registry.try_get<Common::Components::Name>(entity)) {
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputText("##entityName", &name->name);
		}

		// Mesh parts and their effective materials: clicking one routes it
		// into the Material panel (the dedicated editor for that component),
		// the "click a component to open its tool" flow.
		const auto parts = drk::Editors::MaterialTools::collectMeshParts(registry, entity);
		if (!parts.empty()) {
			ImGui::SeparatorText("Materials");
			int partIndex = 0;
			for (const auto part : parts) {
				const auto materialEntity = drk::Editors::MaterialTools::effectiveMaterial(registry, part);
				std::string label = "part " + std::to_string(partIndex);
				if (materialEntity != entt::null && registry.valid(materialEntity))
					if (const auto *materialName = registry.try_get<Common::Components::Name>(materialEntity))
						label = materialName->name;
				if (drk::Editors::MaterialTools::hasOverride(registry, part))
					label += " *";
				ImGui::PushID(static_cast<int>(part));
				if (ImGui::Selectable(label.c_str(), editorState.editedNodeMeshEntity == part))
					editorState.editedNodeMeshEntity = part;  // Material panel follows this
				ImGui::PopID();
				partIndex++;
			}
		}

		// Component-editor registry: one dispatch entry per component type
		// that has a dedicated editor; anything without one just shows its
		// type name. New component editors register here, not in a growing
		// if-chain.
		using ComponentEditor = std::function<void(Root &, entt::entity)>;
		static const std::unordered_map<entt::id_type, ComponentEditor> componentEditors = {
			{ entt::type_id<Lights::Components::Light>().hash(),
				[](Root &root, entt::entity entity) {
					auto &light = root.registry.get<Lights::Components::Light>(entity);
					if (Lights::Editors::LightEditor::Light(light)) {
						root.registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Light>>(
							entity, root.engineState.getFrameCount());
					}
				} },
			{ entt::type_id<Lights::Components::Spotlight>().hash(),
				[](Root &root, entt::entity entity) {
					auto &spotlight = root.registry.get<Lights::Components::Spotlight>(entity);
					auto &lightPerspective = root.registry.get<Lights::Components::LightPerspective>(entity);
					if (Lights::Editors::LightEditor::Spotlight(spotlight, lightPerspective)) {
						root.registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Spotlight>>(
							entity, root.engineState.getFrameCount());
					}
					if (spotlight.targetEntity != entt::null && root.registry.valid(spotlight.targetEntity)) {
						if (ImGui::Button("Select target")) {
							root.selectedEntity = spotlight.targetEntity;
							root.registry.clear<drk::Editors::Components::Selected>();
							root.registry.emplace_or_replace<drk::Editors::Components::Selected>(spotlight.targetEntity);
						}
					}
				} },
			{ entt::type_id<Lights::Components::DirectionalLight>().hash(),
				[](Root &root, entt::entity entity) {
					auto &directionalLight = root.registry.get<Lights::Components::DirectionalLight>(entity);
					Lights::Editors::LightEditor::DirectionalLight(directionalLight);
					if (directionalLight.targetEntity != entt::null && root.registry.valid(directionalLight.targetEntity)) {
						if (ImGui::Button("Select target")) {
							root.selectedEntity = directionalLight.targetEntity;
							root.registry.clear<drk::Editors::Components::Selected>();
							root.registry.emplace_or_replace<drk::Editors::Components::Selected>(
								directionalLight.targetEntity);
						}
					}
				} },
			{ entt::type_id<Spatials::Components::Spatial<Spatials::Components::Relative>>().hash(),
				[](Root &root, entt::entity entity) {
					auto &relativeSpatial =
						root.registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(entity);
					const auto &absoluteSpatial =
						root.registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(entity);
					if (Spatials::Components::SpatialEditor::Spatial(relativeSpatial, absoluteSpatial)) {
						Spatials::Systems::SpatialSystem::makeDirty(root.registry, entity);
					}
				} },
			{ entt::type_id<Cameras::Components::Camera>().hash(),
				[](Root &root, entt::entity entity) {
					auto previousCamera = root.engineState.cameraEntity;
					if (Cameras::Editors::CameraEditor::setActiveCamera(entity, root.globalSystem)) {
						if (previousCamera != entity) {
							root.flyCamController.Attach(entity);
						}
					}
				} },
		};

		for (auto &&curr : registry.storage()) {
			if (auto &storage = curr.second; storage.contains(entity)) {
				const auto typeInfo = storage.type();
				ImGui::SeparatorText(typeInfo.name().data());
				const auto editor = componentEditors.find(typeInfo.hash());
				if (editor != componentEditors.end())
					editor->second(*this, entity);
			}
		}
		ImGui::End();
	};

	// Selection-scoped clip list + transport for whatever's selected (roots
	// are always what carries Selected/AnimationInstance - see
	// renderEntities' root-only walk). Checking a clip's box sets
	// Animation::playing; AnimationSystem::updateAnimations picks it up from
	// there - this panel only ever touches Animation/Name fields, it never
	// drives playback itself.
	void Root::renderAnimations() {
		ImGui::Begin("Animations");
		const auto *animationInstance = selectedEntity != entt::null
			? registry.try_get<Assets::Components::AnimationInstance>(selectedEntity)
			: nullptr;
		if (!animationInstance || animationInstance->animationEntities.empty()) {
			ImGui::TextUnformatted("Select a model instance with animation clips.");
			ImGui::End();
			return;
		}

		if (const auto *modelInstance = registry.try_get<Assets::Components::ModelInstance>(selectedEntity))
			ImGui::TextUnformatted(modelInstance->assetDirectory.c_str());

		if (ImGui::Button("Play all")) {
			for (auto animationEntity : animationInstance->animationEntities)
				registry.get<Animations::Components::Animation>(animationEntity).playing = true;
		}
		ImGui::SameLine();
		if (ImGui::Button("Pause all")) {
			for (auto animationEntity : animationInstance->animationEntities)
				registry.get<Animations::Components::Animation>(animationEntity).playing = false;
		}
		ImGui::SameLine();
		if (ImGui::Button("Stop")) {
			for (auto animationEntity : animationInstance->animationEntities) {
				auto &animation = registry.get<Animations::Components::Animation>(animationEntity);
				animation.playing = false;
				animation.time = 0.0;
			}
		}
		// Transient UI-only control - writes into every listed clip's speed
		// each time it's dragged, rather than being backed by one of them.
		static float speedMultiplier = 1.0f;
		ImGui::SetNextItemWidth(120.0f);
		if (ImGui::SliderFloat("Speed", &speedMultiplier, 0.0f, 3.0f, "%.2fx")) {
			for (auto animationEntity : animationInstance->animationEntities)
				registry.get<Animations::Components::Animation>(animationEntity).speed = speedMultiplier;
		}

		ImGui::Separator();
		ImGui::TextUnformatted("Clip  Playing  Loop  Weight  Time");
		for (auto animationEntity : animationInstance->animationEntities) {
			auto &animation = registry.get<Animations::Components::Animation>(animationEntity);
			auto &name = registry.get<Common::Components::Name>(animationEntity);
			ImGui::PushID((void *)animationEntity);

			ImGui::SetNextItemWidth(140.0f);
			ImGui::InputText("##name", &name.name);
			ImGui::SameLine();
			ImGui::Checkbox("Playing", &animation.playing);
			ImGui::SameLine();
			ImGui::Checkbox("Loop", &animation.loop);
			ImGui::SameLine();
			ImGui::SetNextItemWidth(80.0f);
			ImGui::SliderFloat("Weight", &animation.weight, 0.0f, 1.0f, "%.2f");

			float time = static_cast<float>(animation.time);
			const float duration = static_cast<float>(animation.duration);
			ImGui::SetNextItemWidth(220.0f);
			if (ImGui::SliderFloat("Time", &time, 0.0f, duration, "%.2f"))
				animation.time = time;

			ImGui::PopID();
			ImGui::Separator();
		}
		ImGui::End();
	};

	void Root::handleViewportTools(ImVec2 sceneCursorPosition, vk::Extent3D sceneExtent) {
		using drk::Editors::EditorTool;
		const bool isTextureAlign = editorState.tool == EditorTool::TextureAlign;
		const bool isPlaceDecal = editorState.tool == EditorTool::PlaceDecal;
		if ((!isTextureAlign && !isPlaceDecal) || !ImGui::IsWindowHovered())
			return;
		auto &io = ImGui::GetIO();

		if (isPlaceDecal) {
			if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left) || editorState.decalTexturePath.empty())
				return;
			const auto mousePosition = ImGui::GetMousePos();
			const float localX = mousePosition.x - sceneCursorPosition.x;
			const float localY = mousePosition.y - sceneCursorPosition.y;
			if (localX < 0.0f || localY < 0.0f || localX > static_cast<float>(sceneExtent.width) ||
				localY > static_cast<float>(sceneExtent.height))
				return;
			const auto ray = drk::Editors::ViewportRaycast::buildCameraRay(registry, engineState.cameraEntity, localX,
				localY, static_cast<float>(sceneExtent.width), static_cast<float>(sceneExtent.height));
			const auto hit = drk::Editors::ViewportRaycast::raycastMeshes(registry, ray);
			if (!hit)
				return;
			const auto decalEntity = scenePalette->getDecalFactory().place(
				editorState.decalTexturePath, hit->position, hit->normal, editorState.decalSize);
			if (decalEntity != entt::null) {
				// Select the stamp (so it can be nudged with the gizmo after
				// switching tools) but keep the tool armed for repeat stamping.
				selectedEntity = decalEntity;
				registry.clear<drk::Editors::Components::Selected>();
				registry.emplace<drk::Editors::Components::Selected>(decalEntity);
			}
			return;
		}

		// Texture alignment: drag slides the selected part's texture under
		// the cursor, Alt-drag spins it, scroll zooms. All three write the
		// material's UV transform - on first touch the part's material is
		// cloned into an instance-owned ("unsaved") copy so aligning one wall
		// never shifts every other object sharing the library material.
		const auto partEntity = editorState.editedNodeMeshEntity;
		if (partEntity == entt::null || !registry.valid(partEntity))
			return;
		if (drk::Editors::MaterialTools::effectiveMaterial(registry, partEntity) == entt::null)
			return;

		const float wheel = io.MouseWheel;
		const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f);
		if (wheel == 0.0f && !dragging)
			return;

		const auto materialEntity = drk::Editors::MaterialTools::ensureUniqueMaterial(registry, engineState, partEntity);
		if (materialEntity == entt::null)
			return;
		auto &material = registry.get<Materials::Components::Material>(materialEntity);

		if (wheel != 0.0f) {
			// Scroll up zooms the texture in (fewer repeats -> smaller tiling
			// factor); CSS-background-size-like feel.
			material.uvScale *= std::pow(1.1f, -wheel);
			material.uvScale = glm::clamp(material.uvScale, glm::vec2(0.01f), glm::vec2(64.0f));
		}
		if (dragging && (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f)) {
			if (io.KeyAlt) {
				material.uvRotation += io.MouseDelta.x * 0.01f;
			} else {
				// Screen delta -> UV delta, scaled so a full-viewport drag
				// crosses about one tile at tiling 1; subtracting makes the
				// texture follow the cursor.
				const float sensitivity = 1.5f / static_cast<float>(sceneExtent.height);
				material.uvOffset -=
					glm::vec2(io.MouseDelta.x, io.MouseDelta.y) * sensitivity * glm::max(material.uvScale, glm::vec2(0.05f));
			}
		}
		drk::Editors::MaterialTools::markMaterialChanged(registry, engineState, materialEntity);
	}

	void Root::renderSystemInfos() {
		ImGui::Begin("System");
		ImGui::Text(fmt::format("FPS: {:f}", 1.0f / applicationState.frameTime).c_str());
		ImGui::Text(fmt::format("frame time: {0}", applicationState.frameTime).c_str());
		ImGui::End();
	};

	// Top-right readout (by default) of the GPU resource counts tracked by
	// GpuStatsSystem - meant to make leaks visible at a glance while iterating
	// on entity/resource lifecycle: a number that keeps climbing after
	// Clear/Load level is a leak, one that falls back down is the fix
	// holding. Complements the (much more detailed, per-buffer) "System" and
	// "StorageBuffers" windows above. A regular, dockable panel like any
	// other - only its *initial* position/size is pinned top-right
	// (ImGuiCond_FirstUseEver); a title bar is required for ImGui's
	// drag-to-dock interaction (NoDecoration - which implies NoTitleBar -
	// would leave nothing to drag by), and NoSavedSettings is dropped so a
	// docked placement persists in imgui.ini like every other panel's.
	// AlwaysAutoResize is dropped too - it fights docking, which sizes a
	// window from its dock node instead of its content.
	void Root::renderGpuStatsOverlay() {
		const auto &stats = gpuStatsSystem.getStats();
		const auto *viewport = ImGui::GetMainViewport();
		constexpr float padding = 12.0f;
		ImGui::SetNextWindowPos(
			{ viewport->WorkPos.x + viewport->WorkSize.x - padding, viewport->WorkPos.y + padding },
			ImGuiCond_FirstUseEver,
			{ 1.0f, 0.0f });
		ImGui::SetNextWindowSize({ 220.0f, 0.0f }, ImGuiCond_FirstUseEver);
		ImGui::SetNextWindowBgAlpha(0.55f);
		constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
		if (ImGui::Begin("GPU Stats###GpuStatsOverlay", nullptr, flags)) {
			ImGui::Text("%.0f FPS", stats.fps);
			ImGui::Separator();
			ImGui::Text(
				"VRAM        %6.0f / %.0f MB", stats.vramUsedBytes / (1024.0 * 1024.0), stats.vramBudgetBytes / (1024.0 * 1024.0));
			ImGui::Text("Vtx/idx buffers %5u", stats.vertexIndexBufferCount);
			ImGui::Text("Textures        %5u", stats.textureCount);
			ImGui::Text("Object buffers  %5u", stats.objectBufferCount);
			ImGui::Text("Draw buffers    %5u", stats.drawBufferCount);
			ImGui::Text("Mesh instances  %5u", stats.meshInstanceCount);
		}
		ImGui::End();
	}

	void Root::renderStorageBuffers() {
		ImGui::Begin("StorageBuffers");
		auto frameIndex = 0;
		for (auto& frameState : engineState.frameStates) {
			for (auto& store : frameState.Stores) {
				for (auto& storeBuffer : store.second.get()->stores) {
					ImGui::Text(fmt::format("frame:{0}, type:{1}, buffer index:{2}, count:{3}",
						frameIndex,
						store.first.name(),
						storeBuffer.get()->descriptorArrayElement,
						storeBuffer.get()->count)
						.c_str());
				}
			}
			frameIndex++;
		}
		ImGui::End();
	};
}  // namespace drk::Applications
