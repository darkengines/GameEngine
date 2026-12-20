#pragma once

#include <ImGuizmo.h>
#include <entt/entt.hpp>

namespace drk::Editors::Components {
	// A draggable point in the editor viewport whose manipulation acts on
	// some entity - often itself (e.g. a point light's own position), but
	// not always (e.g. a spotlight's target entity acts on the spotlight).
	// Root::renderGizmoGui() owns the one shared, already-verified-correct
	// transform-decompose math (basis vectors -> scale/rotation/translation)
	// for every Handle, then calls `apply` with the entity it handles
	// passed explicitly - so each handle type's own logic is small, isolated,
	// and testable on its own, instead of growing one shared branching
	// function per new interactive behavior.
	struct Handle {
		entt::entity handledEntity;
		ImGuizmo::OPERATION operation;
		// Optional - null means the generic transform write already applied
		// to this handle's own Spatial is the whole effect (e.g. a point
		// light's translate handle needs nothing further).
		void (*apply)(entt::registry &registry, entt::entity handleEntity, entt::entity handledEntity) = nullptr;
	};
}  // namespace drk::Editors::Components
