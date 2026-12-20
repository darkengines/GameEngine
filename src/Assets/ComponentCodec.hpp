#pragma once

#include <cstring>
#include <entt/entt.hpp>
#include <filesystem>
#include <functional>
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace drk::Assets {
	// Passed to every component codec's load() call. idToEntity maps a
	// file-local entity id (the manifest's "id" field) to the freshly-
	// created entt::entity - built in a first pass, over every entity in the
	// manifest, before any component is loaded, so a component appearing
	// anywhere in the file can reference an entity defined anywhere else in
	// the same file (order only matters between a referenced entity's own
	// components - see BuiltinCodecs.cpp's Bone/BoneMesh note).
	struct ComponentLoadContext {
		entt::registry &registry;
		// File-local id -> created entt::entity. Ids are stable but not
		// necessarily dense/contiguous (an exporter is free to assign any
		// unique integer), so this is a map, not an index into an array.
		const std::unordered_map<int, entt::entity> &idToEntity;
		const std::vector<char> &meshBlob;
		const std::filesystem::path &assetDirectory;
		// Opaque extension point: unused/nullptr for every asset codec
		// (Name/MeshResource/.../TentacleSet) and by AssetManager itself -
		// only a caller-specific codec set that knows its own context type
		// (e.g. Game::Scenes::SceneCodecs, which needs a PrefabFactory&/
		// AssetManager& neither Assets:: nor this struct can depend on)
		// static_casts this back. Zero behavior change for the asset format.
		void *sceneContext = nullptr;
	};

	// Passed to every component codec's save() call. idByEntity maps every
	// exportable entity (assigned up front, in dependency order, before any
	// component is saved - mirrors the load side) to its file-local id.
	struct ComponentSaveContext {
		const entt::registry &registry;
		const std::unordered_map<entt::entity, int> &idByEntity;
		std::vector<char> &meshBlob;
		const std::filesystem::path &assetDirectory;
		// See ComponentLoadContext::sceneContext - same idea, save side.
		void *sceneContext = nullptr;

		size_t appendMeshBytes(const void *data, size_t byteLength) {
			const auto offset = meshBlob.size();
			meshBlob.resize(offset + byteLength);
			if (byteLength > 0)
				std::memcpy(meshBlob.data() + offset, data, byteLength);
			return offset;
		}
	};

	// One codec per component type, registered by type-name string (the
	// manifest's "type" field). Mirrors PrefabRegistry's shape.
	struct ComponentCodec {
		std::function<void(entt::entity target, const nlohmann::json &json, ComponentLoadContext &context)> load;
		// Returns true if `source` carries this codec's component (and wrote
		// it into json) - false means "nothing to write," the caller just
		// skips this type for this entity.
		std::function<bool(entt::entity source, nlohmann::json &json, ComponentSaveContext &context)> save;
	};

	class ComponentRegistry {
		public:
			void registerCodec(std::string type, ComponentCodec codec) {
				indexByType[type] = codecs.size();
				codecs.emplace_back(std::move(type), std::move(codec));
			}

			[[nodiscard]] const ComponentCodec *find(const std::string &type) const {
				const auto found = indexByType.find(type);
				return found == indexByType.end() ? nullptr : &codecs[found->second].second;
			}

			// Registration order, walked by AssetExporter to try every known
			// exportable component type against each entity.
			[[nodiscard]] const std::vector<std::pair<std::string, ComponentCodec>> &all() const { return codecs; }

		private:
			std::vector<std::pair<std::string, ComponentCodec>> codecs;
			std::unordered_map<std::string, size_t> indexByType;
	};

	namespace BuiltinCodecs {
		// Name/MeshResource/Material/MaterialReference/Texture/Bone/
		// BoneMesh/Extremity/AttachmentPoint/TentacleSet - one shared
		// instance, built once, used by both AssetManager (load) and
		// AssetExporter (save).
		const ComponentRegistry &registry();
	}  // namespace BuiltinCodecs
}  // namespace drk::Assets
