
#pragma once

#include "../Models/LightPerspective.hpp"
#include "../Models/Spotlight.hpp"
#include "../Components/Spotlight.hpp"
#include "../../Systems/StorageSystem.hpp"
#include "../Models/Light.hpp"
#include "../../Spatials/Models/Spatial.hpp"
#include "./ShadowMappingSystem.hpp"

namespace drk::Lights::Systems {
	class SpotlightSystem : public drk::Systems::StorageSystem<
		Models::Spotlight,
		Components::Spotlight,
		Stores::StoreItem<Models::Light>,
		Stores::StoreItem<Spatials::Models::Spatial>,
		Stores::StoreItem<Models::LightPerspective>
		> {
		protected:
			ShadowMappingSystem& shadowMappingSystem;
		public:
			SpotlightSystem(
				Engine::EngineState& engineState,
				entt::registry& registry,
				ShadowMappingSystem& shadowMappingSystem
			);
			void update(
				Models::Spotlight& model,
				const Components::Spotlight& component,
				const Stores::StoreItem<Models::Light>& lightStoreItem,
				const Stores::StoreItem<Spatials::Models::Spatial>& spatialStoreItem,
				const Stores::StoreItem<Models::LightPerspective>& lightPerspective
			);
			void processDirtyItems();
			// Creates a spotlight at the origin, aimed along GlmExtensions::front
			// in its own local space (see LightPerspective.relativeFront) -
			// along with an independent target entity it aims itself at (see
			// applySpotlightAim). Move either one via its own Handle-driven
			// gizmo after placement.
			entt::entity createSpotlight();

			// Editors::Components::Handle::apply for both the spotlight's own
			// translate handle and its target's - handledEntity is always the
			// spotlight, regardless of which of the two was just dragged, so
			// this recomputes direction from their current positions either
			// way. Static so it matches Handle::apply's plain function
			// pointer signature (no implicit `this`).
			static void applySpotlightAim(entt::registry &registry, entt::entity handleEntity, entt::entity handledEntity);
	};
}