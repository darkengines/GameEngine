#pragma once
#include <fruit/fruit.h>

#include "../Extensions.hpp"
#include "AssetManager.hpp"

namespace drk::Assets {
	fruit::Component<AssetManager> addAssets() {
		return fruit::createComponent()
			.registerConstructor<AssetManager(entt::registry &)>()
			.install(drk::addRegistry);
	}
}  // namespace drk::Assets
