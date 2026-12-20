#pragma once

#include <entt/entt.hpp>
#include <filesystem>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>
#include <unordered_map>
#include <vector>

#include "../Animations/Components/AnimationBehavior.hpp"
#include "../Animations/Components/QuatKey.hpp"
#include "../Animations/Components/VectorKey.hpp"

namespace drk::Assets {
	// Loads packaged native assets (see NativeAssetFormat.hpp: a directory
	// tree per asset, entities+components dumped generically - see
	// ComponentCodec.hpp/BuiltinCodecs.cpp) into the ECS, caching each
	// mesh/material/texture/bone "definition" by asset directory so repeated
	// instantiate() calls share one set of GPU uploads instead of
	// re-parsing/re-uploading per instance. Mirrors PrefabFactory's
	// colorKey-cached mesh pattern. Never touches Assimp - consumes only the
	// files AssetExporter writes.
	class AssetManager {
		public:
			explicit AssetManager(entt::registry &registry);

			// Every entity the manifest defines, bucketed by which
			// component(s) it carries - the "definition" layer, shared
			// across every instantiate() call for the same directory.
			// boneEntities is in file order, which AssetExporter always
			// writes parent-before-child (topological), so a bone's parent
			// is always found earlier in this list.
			// Animation clips are the one artifact deliberately outside the
			// generic entity/component graph (see NativeAssetFormat.hpp):
			// each is its own file, named + described, referencing bones by
			// name rather than file-local id, since a clip file is meant to
			// be independently readable/shareable. Resolved once at load
			// time (boneEntity is the definition bone entity) and cached
			// here, mirroring how mesh/material definitions are cached.
			struct AnimationChannelDef {
				entt::entity boneEntity = entt::null;
				Animations::Components::AnimationBehavior preState = Animations::Components::AnimationBehavior::Constant;
				Animations::Components::AnimationBehavior postState = Animations::Components::AnimationBehavior::Constant;
				std::vector<Animations::Components::VectorKey> positionKeys;
				std::vector<Animations::Components::VectorKey> scalingKeys;
				std::vector<Animations::Components::QuatKey> rotationKeys;
			};
			struct AnimationClipDef {
				std::string name;
				std::string description;
				double duration = 0.0;
				double ticksPerSecond = 25.0;
				std::vector<AnimationChannelDef> channels;
			};

			struct ModelDefinition {
				std::vector<entt::entity> meshEntities;
				std::vector<entt::entity> boneEntities;
				std::vector<entt::entity> boneMeshEntities;
				std::vector<entt::entity> extremityEntities;        // Extremity-tagged bone entities
				std::vector<entt::entity> attachmentPointEntities;  // AttachmentPoint entities
				std::vector<entt::entity> tentacleSetEntities;      // TentacleSet entities
				std::vector<AnimationClipDef> animationClips;
			};

			// Loads (or returns the already-cached) definition for the asset
			// directory (e.g. "assets/arachnotron") - the manifest is
			// expected at <assetDirectory>/<assetDirectory.filename()>.json.
			// Bumps ReferenceCount on every definition mesh on a cache hit.
			const ModelDefinition &loadModel(const std::filesystem::path &assetDirectory);

			// Builds a fresh Node + one NodeMesh instance per definition
			// mesh, one bone-instance node per definition bone, and (if
			// includeAnimations) one NodeAnimation per clip channel - the
			// "instance" layer on top of the shared "definition" layer
			// loadModel() caches. includeAnimations=false skips animation-
			// clip expansion entirely, for models driven by a procedural
			// system instead of baked clips (mixing both would have the
			// last one each frame clobber the other).
			entt::entity instantiate(const std::filesystem::path &assetDirectory,
				glm::vec3 position,
				glm::quat rotation,
				glm::vec3 scale,
				bool includeAnimations = true);

			// Read-only lookup for a model already loaded via loadModel()/
			// instantiate() - does not load, cache, or bump any reference
			// count. Returns nullptr if assetDirectory was never loaded.
			const ModelDefinition *findLoadedModel(const std::filesystem::path &assetDirectory) const;

			// Tears down one instantiate()'d instance (root + full node
			// subtree), for callers that destroy individual instances rather
			// than relying on the pooling doctrine's "never destroy, only
			// park" pattern (e.g. a scene unload). Not just a recursive
			// Node.children destroy: instantiate() also creates NodeAnimation
			// (+Animation) entities that are reachable only via
			// NodeAnimation.nodeEntity, never via a parent/child edge, so
			// a naive subtree walk would leak them. NodeMeshCollection
			// entities are destroyed too, which fires releaseMeshReference's
			// existing refcount cascade exactly as on any other NodeMesh
			// destroy.
			void destroyInstance(entt::entity rootEntity);

		private:
			entt::registry &registry;
			std::unordered_map<std::string, ModelDefinition> modelCache;  // keyed by assetDirectory.string()

			ModelDefinition loadFromDisk(const std::filesystem::path &assetDirectory);

			// Releases one reference on a definition mesh (and cascades into
			// its material's and textures' own reference counts) when the
			// NodeMesh instance referencing it is destroyed. Connected once,
			// in the constructor, to entt's on_destroy<NodeMesh> signal -
			// coexists with PrefabFactory's identical hook on the same
			// signal, since each only acts on entities present in its own
			// cache/reference-counted set.
			void releaseMeshReference(entt::registry &registry, entt::entity nodeMeshEntity);
	};
}  // namespace drk::Assets
