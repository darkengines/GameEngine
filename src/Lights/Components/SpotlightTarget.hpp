#pragma once

namespace drk::Lights::Components {
	// Tags a spotlight's target entity (see Spotlight::targetEntity) - a
	// plain marker so Root::renderGizmoGui can offer it a translate-only
	// gizmo (a marker point has no meaningful rotation/scale) without an
	// O(spotlights) reverse lookup.
	struct SpotlightTarget {};
}  // namespace drk::Lights::Components
