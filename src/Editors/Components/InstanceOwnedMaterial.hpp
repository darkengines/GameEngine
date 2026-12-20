#pragma once

namespace drk::Editors::Components {
	// Tags a material entity created as a per-object override ("make unique"/
	// texture-alignment tool) - owned by exactly one NodeMesh instance, so it
	// is destroyed together with that instance (see MaterialTools::install).
	// Library/definition materials (shared, cached) never carry this.
	struct InstanceOwnedMaterial {
	};
}  // namespace drk::Editors::Components
