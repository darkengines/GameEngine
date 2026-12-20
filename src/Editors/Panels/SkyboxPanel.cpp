#include "SkyboxPanel.hpp"

#include <algorithm>
#include <imgui.h>

#include "../../Skyboxes/SkyboxLoader.hpp"

namespace drk::Editors::Panels {
	namespace {
		constexpr const char *skyboxesRootPath = "../../../assets/skyboxes";
		// The default skybox committed at the repo root of assets/.
		constexpr const char *legacyCrossPath = "../../../assets/skybox.png";

		// Cross sheets (4x3 tile grid) vs equirectangular panoramas (2:1):
		// distinguished by naming convention rather than decoding the image -
		// cross sheets are named *cross*.png here, plus the pre-existing
		// assets/skybox.png which predates the convention.
		bool isCrossSheet(const std::filesystem::path &path) {
			if (path.generic_string() == legacyCrossPath)
				return true;
			const auto stem = path.stem().string();
			return stem.find("cross") != std::string::npos;
		}
	}  // namespace

	SkyboxPanel::SkyboxPanel(const Devices::DeviceContext &deviceContext, Scenes::Renderers::SceneRenderer &sceneRenderer)
		: deviceContext(deviceContext), sceneRenderer(sceneRenderer) {}

	void SkyboxPanel::scan() {
		skyboxFiles.clear();
		std::error_code errorCode;
		if (std::filesystem::exists(legacyCrossPath, errorCode))
			skyboxFiles.push_back(legacyCrossPath);
		if (std::filesystem::is_directory(skyboxesRootPath, errorCode)) {
			for (const auto &entry : std::filesystem::directory_iterator(skyboxesRootPath, errorCode)) {
				if (!entry.is_regular_file())
					continue;
				auto extension = entry.path().extension().string();
				std::transform(extension.begin(), extension.end(), extension.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
				if (extension == ".hdr" || extension == ".png" || extension == ".jpg" || extension == ".jpeg")
					skyboxFiles.push_back(entry.path());
			}
		}
		std::sort(skyboxFiles.begin(), skyboxFiles.end());
	}

	bool SkyboxPanel::apply(const std::filesystem::path &path) {
		try {
			// Cross sheets keep the LDR fast path; everything else goes
			// through the equirectangular resampler (HDR-preserving).
			if (isCrossSheet(path))
				sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadCubemapCross(deviceContext, path.string()));
			else
				sceneRenderer.setSkybox(Skyboxes::SkyboxLoader::loadEquirectangular(deviceContext, path.string()));
			currentPath = path.generic_string();
			status = "Applied " + path.filename().string();
			return true;
		} catch (const std::exception &exception) {
			status = std::string("Failed: ") + exception.what();
			return false;
		}
	}

	void SkyboxPanel::render() {
		if (ImGui::Begin("Skybox")) {
			ImGui::TextDisabled("assets/skyboxes/ (.hdr equirect HDRI or *_cross.png)");
			if (ImGui::Button("Rescan"))
				scanned = false;
			if (!scanned) {
				scan();
				scanned = true;
			}
			if (!status.empty())
				ImGui::TextWrapped("%s", status.c_str());
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##skyboxFilter", "search...", filter, sizeof(filter));
			ImGui::Separator();
			const std::string needle = filter;
			const auto matches = [&](const std::string &haystack) {
				if (needle.empty())
					return true;
				const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
					[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
				return it != haystack.end();
			};
			for (const auto &file : skyboxFiles) {
				const auto label = file.filename().string();
				if (!matches(label))
					continue;
				const bool isCurrent = currentPath == file.generic_string();
				ImGui::PushID(label.c_str());
				if (ImGui::Selectable(label.c_str(), isCurrent))
					apply(file);
				ImGui::PopID();
			}
			if (skyboxFiles.empty())
				ImGui::TextDisabled("(none found)");
		}
		ImGui::End();
	}
}  // namespace drk::Editors::Panels
