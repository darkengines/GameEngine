
#pragma once
#include "../Models/PointLight.hpp"
#include "../Components/PointLight.hpp"
#include "../../Systems/StorageSystem.hpp"
#include "../Models/Light.hpp"
#include "../../Spatials/Models/Spatial.hpp"
#include "./ShadowMappingSystem.hpp"

namespace drk::Lights::Systems {
	class PointLightSystem : public drk::Systems::StorageSystem<
		Models::PointLight,
		Components::PointLight,
		Stores::StoreItem<Models::Light>,
		Stores::StoreItem<Spatials::Models::Spatial>
		> {
		protected:
			const Devices::DeviceContext& deviceContext;
			ShadowMappingSystem& shadowMappingSystem;
		public:
			PointLightSystem(
				const Devices::DeviceContext& deviceContext,
				Engine::EngineState& engineState,
				entt::registry& registry,
				ShadowMappingSystem& shadowMappingSystem
			);
			void update(
				Models::PointLight& model,
				const Components::PointLight& component,
				const Stores::StoreItem<Models::Light>& lightStoreItem,
				const Stores::StoreItem<Spatials::Models::Spatial>& spatialStoreItem
			) override;
			void processDirtyItems();
			entt::entity createPointLight();
			// Adds the point-light components (Light, PointLight, six cube-face
			// LightPerspective entities + collection) onto an existing entity
			// that already has spatials - used by editor-placed light prefabs.
			static void attachPointLight(entt::registry& registry, entt::entity lightNodeEntity, glm::vec4 color);
	};
}