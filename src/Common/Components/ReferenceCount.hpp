#pragma once

#include <cstdint>

namespace drk::Common::Components {
	// Tags a shared resource entity (mesh, material, texture...) referenced by
	// more than one owner. Owners increment on acquire; the owning system's
	// on_destroy hook decrements and destroys the resource at zero, so it
	// outlives every instance using it and no other.
	struct ReferenceCount {
		uint32_t count = 1;
	};
}  // namespace drk::Common::Components
