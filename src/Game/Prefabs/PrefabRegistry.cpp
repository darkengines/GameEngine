#include "PrefabRegistry.hpp"

#include <stdexcept>

namespace drk::Game::Prefabs {
	void PrefabRegistry::registerPrefab(PrefabDescriptor descriptor) {
		const auto existing = indexByKey.find(descriptor.key);
		if (existing != indexByKey.end()) {
			descriptors[existing->second] = std::move(descriptor);
			return;
		}
		indexByKey[descriptor.key] = descriptors.size();
		descriptors.push_back(std::move(descriptor));
	}

	const PrefabDescriptor *PrefabRegistry::find(const std::string &key) const {
		const auto found = indexByKey.find(key);
		if (found == indexByKey.end())
			return nullptr;
		return &descriptors[found->second];
	}
}  // namespace drk::Game::Prefabs
