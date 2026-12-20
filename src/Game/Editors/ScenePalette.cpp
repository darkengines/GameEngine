#include "ScenePalette.hpp"

#include <filesystem>
#include <glm/gtx/quaternion.hpp>
#include <imgui.h>

#include <limits>

#include "../../Assets/Components/ModelInstance.hpp"
#include "../../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../../Editors/Components/Selected.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Levels/SceneSerializer.hpp"

namespace drk::Game::Editors {
	namespace {
		// Working-directory-relative, matching every other AssetManager
		// caller's convention in this codebase (e.g. EnemySystem's
		// walkerAssetPath) - drk.exe/drkgame.exe both run with the build
		// directory as cwd.
		constexpr const char *assetsRootPath = "../../../assets";
	}  // namespace

	ScenePalette::ScenePalette(entt::registry &registry, Engine::EngineState &engineState)
		: registry(registry),
		  engineState(engineState),
		  prefabFactory(registry),
		  assetManager(registry),
		  decalFactory(registry),
		  saveDialog(ImGuiFileBrowserFlags_SelectDirectory | ImGuiFileBrowserFlags_CreateNewDir),
		  loadDialog(ImGuiFileBrowserFlags_SelectDirectory) {
		saveDialog.SetTitle("Save scene");
		loadDialog.SetTitle("Load scene");
	}

	void ScenePalette::scanAssetDirectories() {
		assetDirectories.clear();
		std::error_code errorCode;
		if (!std::filesystem::is_directory(assetsRootPath, errorCode))
			return;
		for (const auto &entry : std::filesystem::directory_iterator(assetsRootPath, errorCode)) {
			if (!entry.is_directory())
				continue;
			const auto name = entry.path().filename().string();
			if (std::filesystem::exists(entry.path() / (name + ".json")))
				assetDirectories.push_back((std::filesystem::path(assetsRootPath) / name).generic_string());
		}
	}

	// Normalizes so the model's largest dimension is ~2m, from the
	// definition meshes' authored-space bounds - an FBX/glTF import is often
	// authored in centimeters (e.g. a Mixamo character is ~180 units tall),
	// and placing it at scale 1 puts the camera essentially inside a ~180m
	// giant, which reads as "nothing rendered" (everything is behind the
	// near/far clip or the camera is inside its geometry). Falls back to 1
	// if the asset has no usable mesh bounds.
	glm::vec3 ScenePalette::computeInitialScale(const std::string &assetDirectory) {
		try {
			const auto &definition = assetManager.loadModel(assetDirectory);
			glm::vec3 minCorner(std::numeric_limits<float>::max());
			glm::vec3 maxCorner(std::numeric_limits<float>::lowest());
			bool any = false;
			for (const auto meshEntity : definition.meshEntities) {
				const auto *aabb = registry.try_get<BoundingVolumes::Components::AxisAlignedBoundingBox>(meshEntity);
				if (!aabb)
					continue;
				minCorner = glm::min(minCorner, glm::vec3(aabb->center - aabb->extent));
				maxCorner = glm::max(maxCorner, glm::vec3(aabb->center + aabb->extent));
				any = true;
			}
			if (!any)
				return glm::vec3(1.0f);
			const auto size = maxCorner - minCorner;
			const float largest = glm::max(size.x, glm::max(size.y, size.z));
			return largest > 0.0001f ? glm::vec3(2.0f / largest) : glm::vec3(1.0f);
		} catch (const std::exception &) {
			return glm::vec3(1.0f);  // unreadable asset: place() will fail loudly with its own scale
		}
	}

	void ScenePalette::placeWithRememberedScale(const std::string &assetDirectory) {
		auto [scaleEntry, inserted] = autoScaleByAssetDirectory.try_emplace(assetDirectory, glm::vec3(1.0f));
		if (inserted)
			scaleEntry->second = computeInitialScale(assetDirectory);
		place(assetDirectory, scaleEntry->second);
	}

	void ScenePalette::place(const std::string &assetDirectory, glm::vec3 scale) {
		if (engineState.cameraEntity == entt::null)
			return;
		const auto &cameraSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(engineState.cameraEntity);
		const auto forward = cameraSpatial.rotation * glm::vec3(0.0f, 0.0f, -1.0f);
		const auto position = glm::vec3(cameraSpatial.position) + forward * 8.0f;

		const auto entity = assetManager.instantiate(assetDirectory, position, glm::identity<glm::quat>(), scale);
		registry.emplace<Assets::Components::ModelInstance>(entity, Assets::Components::ModelInstance{ assetDirectory, true });
		registry.clear<drk::Editors::Components::Selected>();
		registry.emplace<drk::Editors::Components::Selected>(entity);
		Spatials::Systems::SpatialSystem::makeDirty(registry, entity);
	}

	void ScenePalette::render() {
		if (ImGui::Begin("Scenes")) {
			ImGui::TextUnformatted("Place references to assets/<name>/ models;");
			ImGui::TextUnformatted("saved/loaded together with placed prefabs.");
			if (ImGui::Button("Rescan assets/"))
				assetDirectoriesScanned = false;
			if (!assetDirectoriesScanned) {
				scanAssetDirectories();
				assetDirectoriesScanned = true;
			}
			ImGui::Separator();
			for (const auto &assetDirectory : assetDirectories) {
				auto [scaleEntry, inserted] = nextScaleByAssetDirectory.try_emplace(assetDirectory, glm::vec3(1.0f));
				ImGui::PushID(assetDirectory.c_str());
				if (ImGui::Button(std::filesystem::path(assetDirectory).filename().string().c_str(), ImVec2(160.0f, 0.0f)))
					place(assetDirectory, scaleEntry->second);
				ImGui::SameLine();
				ImGui::SetNextItemWidth(180.0f);
				ImGui::DragFloat3("##scale", &scaleEntry->second.x, 0.001f, 0.001f, 10.0f, "%.3f");
				ImGui::PopID();
			}
			ImGui::Separator();
			if (ImGui::Button("Save scene..."))
				saveDialog.Open();
			ImGui::SameLine();
			if (ImGui::Button("Load scene..."))
				loadDialog.Open();
			ImGui::SameLine();
			if (ImGui::Button("Clear scene"))
				Levels::SceneSerializer::clear(registry, assetManager);
		}
		ImGui::End();

		saveDialog.Display();
		if (saveDialog.HasSelected()) {
			Levels::SceneSerializer::save(registry, saveDialog.GetSelected());
			saveDialog.ClearSelected();
		}
		loadDialog.Display();
		if (loadDialog.HasSelected()) {
			Levels::SceneSerializer::clear(registry, assetManager);
			Levels::SceneSerializer::load(
				registry, prefabFactory, assetManager, loadDialog.GetSelected(), false, &decalFactory);
			loadDialog.ClearSelected();
		}
	}
}  // namespace drk::Game::Editors
