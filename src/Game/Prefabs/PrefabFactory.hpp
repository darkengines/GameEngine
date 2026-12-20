#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <array>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>
#include <map>
#include <string>

#include "PrefabRegistry.hpp"

namespace drk::Game::Prefabs {
	struct PrefabDef {
		std::string type = "Wall";
		glm::vec3 position{ 0.0f };
		glm::quat rotation = glm::identity<glm::quat>();
		glm::vec3 size{ 1.0f };
	};

	// Instantiates game entities from prefab definitions: colored primitive
	// visuals plus static Jolt box colliders for solids. Composites (stairs,
	// arch, corridor) are a parent node with generated box children, movable
	// as one unit through the scene-graph propagation. Mesh and material
	// entities are cached per color so instances share GPU data.
	//
	// Which prefab kinds exist is data, not code: instantiate() looks the
	// type key up in a PrefabRegistry instead of switching on a closed enum.
	// Built-ins are registered in the constructor; call registerPrefab() to
	// add more from anywhere (see PrefabRegistry.hpp for the descriptor
	// shape) without touching this class.
	class PrefabFactory {
		public:
			explicit PrefabFactory(entt::registry &registry);
			// Creates the prefab and tags its root with PrefabInstance.
			// withColliders=false skips physics (editor-only markers etc).
			// Throws if the type key is not registered.
			entt::entity instantiate(const PrefabDef &definition, bool withColliders = true);

			void registerPrefab(PrefabDescriptor descriptor) { prefabRegistry.registerPrefab(std::move(descriptor)); }
			const PrefabRegistry &getRegistry() const { return prefabRegistry; }

			// Shared primitive builders, also used for enemies/projectiles.
			entt::entity createBoxVisual(glm::vec3 position, glm::quat rotation, glm::vec3 size, glm::vec4 color);
			entt::entity createSphereVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color);

			struct UniqueVisual {
				entt::entity nodeEntity;
				entt::entity materialEntity;
			};
			// Variants with a dedicated mesh+material instance so the material
			// can be mutated per entity (hit flashes) without affecting others.
			UniqueVisual createUniqueBoxVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color);
			UniqueVisual createUniqueSphereVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color);

		protected:
			entt::registry &registry;
			PrefabRegistry prefabRegistry;
			std::map<std::array<int, 4>, entt::entity> cubeMeshCache;
			std::map<std::array<int, 4>, entt::entity> sphereMeshCache;

			void registerBuiltinPrefabs();

			entt::entity getCubeMesh(glm::vec4 color);
			entt::entity getSphereMesh(glm::vec4 color);
			entt::entity createNode(entt::entity meshEntity, glm::vec3 position, glm::quat rotation, glm::vec3 size);
			void addStaticBoxBody(entt::entity entity, glm::vec3 size);

			// Releases one reference on the mesh (and its dedicated material)
			// that a destroyed NodeMesh instance was using, destroying both once
			// nothing references them and dropping any cache entry pointing at
			// the mesh. Connected once, in the constructor, to entt's
			// on_destroy<NodeMesh> signal - covers every prefab/enemy visual
			// engine-wide without call sites needing to know about it.
			void releaseMeshReference(entt::registry &registry, entt::entity nodeMeshEntity);

			// Empty scene-graph node used as the root of composite prefabs.
			entt::entity createGroupRoot(glm::vec3 position, glm::quat rotation);
			// Box child parented to a group root; the absolute spatial is
			// composed immediately so colliders are created at the right spot.
			entt::entity addChildBox(entt::entity parent,
				glm::vec3 parentPosition,
				glm::quat parentRotation,
				glm::vec3 localPosition,
				glm::vec3 size,
				glm::vec4 color,
				bool withCollider);

			entt::entity instantiateStairs(const PrefabDef &definition, bool withColliders);
			entt::entity instantiateArch(const PrefabDef &definition, bool withColliders);
			entt::entity instantiateCorridor(const PrefabDef &definition, bool withColliders);
			entt::entity instantiatePointLight(const PrefabDef &definition, bool withColliders);
	};
}  // namespace drk::Game::Prefabs
