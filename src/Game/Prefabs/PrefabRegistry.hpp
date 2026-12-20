#pragma once

#include <entt/entt.hpp>
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <unordered_map>
#include <vector>

namespace drk::Game::Prefabs {
	class PrefabFactory;
	struct PrefabDef;

	// Everything the factory and the editor palette need to know about one
	// kind of placeable prefab. Registering a new kind is the only step
	// required to make it instantiable, saveable/loadable and paletted - no
	// central switch statement to extend.
	struct PrefabDescriptor {
		// An extra palette button that places this same registry key with a
		// different preset size/rotation - e.g. "Ramp" is not its own kind,
		// it's a Floor placed pre-tilted 25 degrees. The saved `type` string
		// is always the owning descriptor's `key`; only the placement preset
		// differs.
		struct PaletteVariant {
			std::string label;
			glm::vec3 size;
			float tiltDegrees = 0.0f;
		};

		std::string key;             // JSON/registry identity, e.g. "Floor"
		std::string displayName;     // palette button label
		glm::vec3 defaultSize{ 1.0f };
		float paletteTiltDegrees = 0.0f;  // editor placement preset for the base button
		std::function<entt::entity(PrefabFactory &, const PrefabDef &, bool withColliders)> construct;
		std::vector<PaletteVariant> paletteVariants;
	};

	// Open, keyed catalogue of prefab kinds. Insertion order is preserved so
	// the editor palette lists kinds in a stable, predictable order.
	class PrefabRegistry {
		public:
			void registerPrefab(PrefabDescriptor descriptor);
			const PrefabDescriptor *find(const std::string &key) const;
			const std::vector<PrefabDescriptor> &all() const { return descriptors; }

		private:
			std::vector<PrefabDescriptor> descriptors;
			std::unordered_map<std::string, size_t> indexByKey;
	};
}  // namespace drk::Game::Prefabs
