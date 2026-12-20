#pragma once
#include <GLFW/glfw3.h>
#include "../Windows/Window.hpp"
#include "../Controllers/FlyCamController.hpp"
#include <glm/glm.hpp>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <imgui.h>
#include "../Applications/Helpers.hpp"

namespace drk::UserInterfaces {
	class UserInterface {
		protected:
			const Windows::Window& window;
			bool isVisible;
			bool isExplorationMode = false;
			Controllers::FlyCamController& flyCamController;
			entt::registry &registry;

		public:
			UserInterface(Windows::Window& window, Controllers::FlyCamController& flyCamController, entt::registry& registry)
				: window(window), isVisible(false), flyCamController(flyCamController), registry(registry) {}
			// Set by Root while a tool that uses Alt as a modifier (texture
			// alignment's Alt-drag rotate) is active, so holding Alt doesn't
			// also flip fly-cam mode mid-gesture.
			bool suppressExplorationToggle = false;

			void HandleKeyboardEvents() {
				// The old ImGuiKey_X -> setupCubeOnly(registry) debug helper
				// lived here; removed - it fired even while typing an X into
				// any text field, silently spawning a debug cube per press.
				if (ImGui::IsKeyPressed(ImGuiKey::ImGuiKey_LeftAlt) && !suppressExplorationToggle &&
					!ImGui::GetIO().WantTextInput) {
					int cursorMode;
					isExplorationMode = !isExplorationMode;
					if (isExplorationMode) {
						isVisible = false;
						//cursorMode = ImGuiMouseCursor_None;
						cursorMode = GLFW_CURSOR_DISABLED;
						glm::vec<2, double> cursorPosition;
						glfwGetCursorPos(window.GetWindow(), &cursorPosition.x, &cursorPosition.y);
						flyCamController.LastMousePosition = cursorPosition;
						flyCamController.MousePosition = cursorPosition;
					} else {
						isVisible = true;
						//cursorMode = ImGuiMouseCursor_Arrow;
						cursorMode = GLFW_CURSOR_NORMAL;
						flyCamController.LastMousePosition = std::nullopt;
						flyCamController.MousePosition = std::nullopt;
					}
					//ImGui::SetMouseCursor(cursorMode);
					glfwFocusWindow(window.GetWindow());
					glfwSetInputMode(window.GetWindow(), GLFW_CURSOR, cursorMode);
				}
			}

			void OnCursorPositionEvent(double xpos, double ypos) {}
			void OnMouseButtonEvent(int button, int action, int mods) {}
			bool IsVisible() const { return isVisible; }
			bool IsExplorationMode() const { return isExplorationMode; }
	};
}
