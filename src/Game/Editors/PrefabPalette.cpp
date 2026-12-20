#include "PrefabPalette.hpp"

#include <imgui.h>

#include <glm/gtx/quaternion.hpp>

#include "../../Editors/Components/Selected.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/PrefabInstance.hpp"
#include "../Levels/LevelSerializer.hpp"

namespace drk::Game::Editors {
	PrefabPalette::PrefabPalette(entt::registry &registry, Engine::EngineState &engineState)
		: registry(registry),
		  engineState(engineState),
		  prefabFactory(registry),
		  saveDialog(ImGuiFileBrowserFlags_EnterNewFilename | ImGuiFileBrowserFlags_CreateNewDir),
		  loadDialog(0) {
		saveDialog.SetTitle("Save level");
		saveDialog.SetTypeFilters({ ".json" });
		loadDialog.SetTitle("Load level");
		loadDialog.SetTypeFilters({ ".json" });
	}

	void PrefabPalette::place(const std::string &type, glm::vec3 size, glm::quat rotation) {
		if (engineState.cameraEntity == entt::null)
			return;
		const auto &cameraSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(engineState.cameraEntity);
		const auto forward = cameraSpatial.rotation * glm::vec3(0.0f, 0.0f, -1.0f);
		auto position = glm::vec3(cameraSpatial.position) + forward * 8.0f;

		const auto entity = prefabFactory.instantiate({ type, position, rotation, size });
		registry.clear<drk::Editors::Components::Selected>();
		registry.emplace<drk::Editors::Components::Selected>(entity);
		Spatials::Systems::SpatialSystem::makeDirty(registry, entity);
	}

	void PrefabPalette::renderButton(
		const std::string &buttonKey, const char *label, const std::string &type, float tiltDegrees, glm::vec3 defaultSize) {
		auto [sizeEntry, inserted] = nextSizeByButtonKey.try_emplace(buttonKey, defaultSize);
		ImGui::PushID(buttonKey.c_str());
		if (ImGui::Button(label, ImVec2(160.0f, 0.0f))) {
			const auto rotation = tiltDegrees != 0.0f
				? glm::angleAxis(glm::radians(tiltDegrees), glm::vec3(1.0f, 0.0f, 0.0f))
				: glm::identity<glm::quat>();
			place(type, sizeEntry->second, rotation);
		}
		ImGui::SameLine();
		ImGui::SetNextItemWidth(180.0f);
		ImGui::DragFloat3("##size", &sizeEntry->second.x, 0.1f, 0.1f, 100.0f, "%.1f");
		ImGui::PopID();
	}

	void PrefabPalette::render() {
		if (ImGui::Begin("Prefabs")) {
			ImGui::TextUnformatted("Click to place 8m in front of the camera;");
			ImGui::TextUnformatted("the gizmo grabs the new prefab immediately.");
			ImGui::Separator();
			// Automatically in sync with whatever is registered - no static
			// list to hand-maintain when a new prefab kind is added.
			for (const auto &descriptor : prefabFactory.getRegistry().all()) {
				renderButton(descriptor.key, descriptor.displayName.c_str(), descriptor.key, descriptor.paletteTiltDegrees,
					descriptor.defaultSize);
				for (size_t variantIndex = 0; variantIndex < descriptor.paletteVariants.size(); variantIndex++) {
					const auto &variant = descriptor.paletteVariants[variantIndex];
					renderButton(descriptor.key + "#" + std::to_string(variantIndex), variant.label.c_str(), descriptor.key,
						variant.tiltDegrees, variant.size);
				}
			}
			ImGui::Separator();
			if (ImGui::Button("Save level..."))
				saveDialog.Open();
			ImGui::SameLine();
			if (ImGui::Button("Load level..."))
				loadDialog.Open();
			ImGui::SameLine();
			if (ImGui::Button("Clear level"))
				Levels::LevelSerializer::clear(registry);
		}
		ImGui::End();

		saveDialog.Display();
		if (saveDialog.HasSelected()) {
			auto path = saveDialog.GetSelected().string();
			if (path.find(".json") == std::string::npos)
				path += ".json";
			Levels::LevelSerializer::save(registry, path);
			saveDialog.ClearSelected();
		}
		loadDialog.Display();
		if (loadDialog.HasSelected()) {
			Levels::LevelSerializer::clear(registry);
			Levels::LevelSerializer::load(registry, prefabFactory, loadDialog.GetSelected().string(), false);
			loadDialog.ClearSelected();
		}
	}
}  // namespace drk::Game::Editors
