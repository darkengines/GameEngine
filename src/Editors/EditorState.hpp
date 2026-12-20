#pragma once

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <string>

namespace drk::Editors {
	// Which interactive tool owns viewport input. Select..Universal drive the
	// transform gizmo (and click-to-pick); TextureAlign redirects drags to the
	// selected part's material UV transform; PlaceDecal turns clicks into
	// decal placement.
	enum class EditorTool {
		Select,
		Move,
		Rotate,
		Scale,
		Universal,
		TextureAlign,
		PlaceDecal,
	};

	// Shared state of the editor's interactive tools - owned by Root, handed
	// by reference to the panels that read/write it (ToolPalette sets the
	// active tool, MaterialEditor/DecalsPanel read+write their own fields,
	// Root's viewport code dispatches input on it).
	struct EditorState {
		EditorTool tool = EditorTool::Select;

		bool snapEnabled = false;
		float translateSnap = 0.5f;
		float rotateSnapDegrees = 15.0f;
		float scaleSnap = 0.25f;

		// The NodeMesh instance entity whose material the Material panel is
		// editing - set by the viewport picker (the part actually hit) and by
		// the Material panel's part list.
		entt::entity editedNodeMeshEntity = entt::null;

		// Decal placement: texture file picked in the Decals panel (empty =
		// nothing to place) and the world-space size of the next decal.
		std::string decalTexturePath;
		glm::vec2 decalSize{ 0.5f, 0.5f };
	};
}  // namespace drk::Editors
