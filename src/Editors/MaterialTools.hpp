#pragma once

#include <entt/entt.hpp>
#include <vector>

#include "../Engine/EngineState.hpp"

namespace drk::Editors {
	// Per-object material override plumbing shared by the Material panel and
	// the viewport texture-alignment tool. The override itself is just a
	// MaterialReference component on the NodeMesh instance entity (see
	// MeshSystem::updateDraw); these helpers keep the GPU side in sync and
	// manage the lifetime of instance-owned ("unsaved") materials.
	class MaterialTools {
		public:
			// Connects the on_destroy hook that destroys an instance-owned
			// override material together with its owning NodeMesh instance.
			// Call once (Root's constructor).
			static void install(entt::registry &registry);

			// The material the given NodeMesh instance currently renders
			// with: its override if present, else the shared mesh's material.
			// entt::null if the entity isn't a mesh instance.
			static entt::entity effectiveMaterial(entt::registry &registry, entt::entity nodeMeshEntity);

			static bool hasOverride(entt::registry &registry, entt::entity nodeMeshEntity);

			// Returns the instance's own mutable material, cloning the
			// currently-effective one into a new InstanceOwnedMaterial-tagged
			// entity on first use ("make unique"). Texture entities are
			// shared with the source material, only the Material component is
			// copied.
			static entt::entity ensureUniqueMaterial(
				entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity);

			// Points the instance at an existing (library) material. Destroys
			// a previously instance-owned override, if any.
			static void setMaterialOverride(entt::registry &registry,
				Engine::EngineState &engineState,
				entt::entity nodeMeshEntity,
				entt::entity materialEntity);

			// Back to the shared mesh material (destroys an instance-owned
			// override, if any).
			static void clearMaterialOverride(
				entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity);

			// Marks an edited material for GPU re-upload.
			static void markMaterialChanged(
				entt::registry &registry, Engine::EngineState &engineState, entt::entity materialEntity);

			// Re-syncs the instance's draw (per-draw material location and
			// transparency flag) after its material reference changed.
			static void resyncDraw(entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity);

			// The root's NodeMesh instance entities in stable depth-first
			// scene-graph order (NodeMeshCollection order at each node, then
			// children in order) - reproducible across a save/load round trip,
			// which is what lets a scene reference "part 2 of this placement".
			static std::vector<entt::entity> collectMeshParts(entt::registry &registry, entt::entity rootEntity);

		private:
			static void onNodeMeshDestroyed(entt::registry &registry, entt::entity nodeMeshEntity);
	};
}  // namespace drk::Editors
