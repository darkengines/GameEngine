#include "ToolPalette.hpp"

#include <imgui.h>

namespace drk::Editors::Panels {
	namespace {
		struct ToolButton {
			EditorTool tool;
			const char *label;
			const char *tooltip;
		};
		constexpr ToolButton toolButtons[] = {
			{ EditorTool::Select, "Select", "Click objects in the viewport to select them (universal gizmo)" },
			{ EditorTool::Move, "Move", "Translate the selection" },
			{ EditorTool::Rotate, "Rotate", "Rotate the selection" },
			{ EditorTool::Scale, "Scale", "Scale the selection" },
			{ EditorTool::Universal, "Universal", "Combined translate/rotate/scale gizmo" },
			{ EditorTool::TextureAlign, "Texture align",
				"Drag on the selected object to slide its texture; hold Alt to rotate it, scroll to zoom" },
			{ EditorTool::PlaceDecal, "Place decal", "Click a surface to stamp the decal picked in the Decals panel" },
		};
	}  // namespace

	void ToolPalette::render() {
		if (ImGui::Begin("Tools")) {
			const float fullWidth = ImGui::GetContentRegionAvail().x;
			for (const auto &button : toolButtons) {
				const bool active = editorState.tool == button.tool;
				if (active) {
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				}
				if (ImGui::Button(button.label, ImVec2(fullWidth, 0.0f)))
					editorState.tool = button.tool;
				if (active)
					ImGui::PopStyleColor();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
					ImGui::SetTooltip("%s", button.tooltip);
			}

			ImGui::Separator();
			ImGui::Checkbox("Snap", &editorState.snapEnabled);
			ImGui::SetNextItemWidth(110.0f);
			ImGui::DragFloat("Move step", &editorState.translateSnap, 0.05f, 0.01f, 10.0f, "%.2f m");
			ImGui::SetNextItemWidth(110.0f);
			ImGui::DragFloat("Rotate step", &editorState.rotateSnapDegrees, 1.0f, 1.0f, 90.0f, "%.0f deg");
			ImGui::SetNextItemWidth(110.0f);
			ImGui::DragFloat("Scale step", &editorState.scaleSnap, 0.05f, 0.01f, 2.0f, "%.2f");
		}
		ImGui::End();
	}
}  // namespace drk::Editors::Panels
