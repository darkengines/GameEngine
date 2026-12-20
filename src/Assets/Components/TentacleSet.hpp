#pragma once

#include <entt/entt.hpp>
#include <vector>

namespace drk::Assets::Components {
	// A named group of same-shaped Extremitys (e.g. "5 tentacles"), expanded
	// once at export time from an ImportConfig pattern - kept in the file as
	// a query/grouping convenience for gameplay code, not a runtime
	// generator.
	struct TentacleSet {
		std::vector<entt::entity> memberEntities;
	};
}  // namespace drk::Assets::Components
