#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "../../Devices/DeviceContext.hpp"
#include "../../Scenes/Renderers/SceneRenderer.hpp"

namespace drk::Editors::Panels {
	// "Skybox" panel: lists assets/skyboxes/ (equirectangular .hdr HDRIs and
	// horizontal-cross .png sheets) and swaps the scene's skybox on click.
	class SkyboxPanel {
		public:
			SkyboxPanel(const Devices::DeviceContext &deviceContext, Scenes::Renderers::SceneRenderer &sceneRenderer);
			void render();

			// The path applied last (relative, as listed) - what a scene save
			// records. Empty until the user picks one.
			[[nodiscard]] const std::string &currentSkyboxPath() const { return currentPath; }
			// Applies a skybox by path (used by scene load). Returns false and
			// leaves the current skybox alone on failure.
			bool apply(const std::filesystem::path &path);

		private:
			const Devices::DeviceContext &deviceContext;
			Scenes::Renderers::SceneRenderer &sceneRenderer;
			std::vector<std::filesystem::path> skyboxFiles;
			bool scanned = false;
			std::string currentPath;
			std::string status;
			// Search box - the full ambientCG HDRI import is 400+ files.
			char filter[128] = {};

			void scan();
	};
}  // namespace drk::Editors::Panels
