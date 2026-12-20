#pragma once

#include <glm/glm.hpp>

#include "../../Spatials/Models/Spatial.hpp"
#include "../../Systems/StorageSystem.hpp"
#include "../Components/DirectionalLight.hpp"
#include "../Models/DirectionalLight.hpp"
#include "../Models/Light.hpp"
#include "./ShadowMappingSystem.hpp"

namespace drk::Lights::Systems {
	// Cascaded shadow mapping: each directional light owns
	// DirectionalLight::cascadeCount LightPerspective entities whose ortho
	// matrices are refitted to camera-frustum slices every frame (bounding
	// sphere fit + texel snapping so the maps don't shimmer under motion).
	class DirectionalLightSystem : public drk::Systems::StorageSystem<
		Models::DirectionalLight,
		Components::DirectionalLight,
		Stores::StoreItem<Models::Light>,
		Stores::StoreItem<Spatials::Models::Spatial>
		> {
		protected:
			const Devices::DeviceContext& deviceContext;
			ShadowMappingSystem& shadowMappingSystem;
			static constexpr uint32_t cascadeResolution = 2048;
			void ensureCascades(entt::entity lightEntity, Components::DirectionalLight& directionalLight);
		public:
			DirectionalLightSystem(
				const Devices::DeviceContext& deviceContext,
				Engine::EngineState& engineState,
				entt::registry& registry,
				ShadowMappingSystem& shadowMappingSystem
			);
			void update(
				Models::DirectionalLight& model,
				const Components::DirectionalLight& directionalLight,
				const Stores::StoreItem<Models::Light>& lightStoreItem,
				const Stores::StoreItem<Spatials::Models::Spatial>& spatialStoreItem
			) override;
			void processDirtyItems();
			// position: purely a placement/gizmo convenience (directional
			// lighting itself is position-independent) - defaults to the
			// origin for callers that don't care, e.g. drkgame. Also creates
			// an independent target entity this light aims itself at (see
			// applyDirectionalAim) - direction is derived from position, not
			// the other way around, so passing an already-normalized
			// direction and the default position both work as before.
			entt::entity createDirectionalLight(glm::vec3 direction, glm::vec3 color, glm::vec3 position = glm::vec3(0.0f));

			// Editors::Components::Handle::apply for both the light's own
			// translate handle and its target's - handledEntity is always
			// the light. Static so it matches Handle::apply's plain function
			// pointer signature (no implicit `this`).
			static void applyDirectionalAim(entt::registry &registry, entt::entity handleEntity, entt::entity handledEntity);
	};
}
