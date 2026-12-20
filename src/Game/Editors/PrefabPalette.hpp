#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <imgui.h>
// imgui.h must come first.
#include <imfilebrowser.h>

#include <entt/entt.hpp>
#include <string>
#include <unordered_map>

#include "../../Engine/EngineState.hpp"
#include "../Prefabs/PrefabFactory.hpp"

namespace drk::Game::Editors {
	// Editor panel for level authoring: one button per prefab (placed in front
	// of the camera and immediately selected for the gizmo), per-type default
	// sizes, and JSON save/load of the whole level.
	// See docs/LevelEditor.md for the prefab catalogue.
	class PrefabPalette {
		public:
			PrefabPalette(entt::registry &registry, Engine::EngineState &engineState);
			void render();

		protected:
			entt::registry &registry;
			Engine::EngineState &engineState;
			Prefabs::PrefabFactory prefabFactory;
			ImGui::FileBrowser saveDialog;
			ImGui::FileBrowser loadDialog;
			// Persists the editable size next to each palette button (base
			// entries keyed by registry key, variants by "key#index") across
			// frames. Populated lazily from the descriptor/variant's default
			// size on first render.
			std::unordered_map<std::string, glm::vec3> nextSizeByButtonKey;

			void place(const std::string &type, glm::vec3 size, glm::quat rotation);
			void renderButton(const std::string &buttonKey, const char *label, const std::string &type, float tiltDegrees, glm::vec3 defaultSize);
	};
}  // namespace drk::Game::Editors
