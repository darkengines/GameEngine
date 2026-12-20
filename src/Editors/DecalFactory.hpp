#pragma once

#include <entt/entt.hpp>
#include <filesystem>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <map>
#include <string>

namespace drk::Editors {
	// Builds decal entities: a unit quad mesh (facing +Z) with the decal
	// texture on an alpha-blended material, placed a few millimetres off the
	// hit surface along its normal. Each decal owns its quad mesh + material
	// entities (destroyed with it); texture entities are cached per path and
	// shared between decals stamped from the same image.
	class DecalFactory {
		public:
			explicit DecalFactory(entt::registry &registry) : registry(registry) {}

			// position: surface hit point; normal: surface normal (the quad
			// faces along it); rotationAroundNormal in radians.
			entt::entity place(const std::filesystem::path &texturePath,
				glm::vec3 position,
				glm::vec3 normal,
				glm::vec2 size,
				float rotationAroundNormal = 0.0f);

			// Same quad, but with an explicit transform (scene reload path).
			entt::entity placeWithTransform(const std::filesystem::path &texturePath,
				glm::vec3 position,
				glm::quat rotation,
				glm::vec2 size);

			// Destroys one decal root: quad NodeMesh instance (whose destroy
			// hooks cascade into the owned mesh + material), then the root
			// node itself. Texture entities stay cached (other decals may
			// share them). Static: needs no factory state, so scene clear can
			// call it without one.
			static void destroy(entt::registry &registry, entt::entity decalRootEntity);

		private:
			entt::registry &registry;
			std::map<std::string, entt::entity> textureEntitiesByPath;

			entt::entity getTextureEntity(const std::filesystem::path &texturePath);
	};
}  // namespace drk::Editors
