#pragma once

#include "../EditorState.hpp"

namespace drk::Editors::Panels {
	// "Tools" panel: one exclusive button per viewport tool (pick/move/
	// rotate/scale/universal gizmo, texture alignment, decal placement) plus
	// the snapping settings the gizmo tools share.
	class ToolPalette {
		public:
			explicit ToolPalette(EditorState &editorState) : editorState(editorState) {}
			void render();

		private:
			EditorState &editorState;
	};
}  // namespace drk::Editors::Panels
