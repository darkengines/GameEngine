#include "SpotlightSystem.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/ext.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>

#include "../../Common/Components/Name.hpp"
#include "../../Editors/Components/Handle.hpp"
#include "../../GlmExtensions.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../Components/Light.hpp"
#include "../Components/LightPerspective.hpp"
#include "../Components/SpotlightTarget.hpp"

namespace drk::Lights::Systems {
	SpotlightSystem::SpotlightSystem(
		Engine::EngineState& engineState,
		entt::registry& registry,
		ShadowMappingSystem& shadowMappingSystem
	) : StorageSystem(engineState, registry), shadowMappingSystem(shadowMappingSystem) {}
	void SpotlightSystem::update(
		Models::Spotlight& model,
		const Components::Spotlight& component,
		const Stores::StoreItem<Models::Light>& lightStoreItem,
		const Stores::StoreItem<Spatials::Models::Spatial>& spatialStoreItem,
		const Stores::StoreItem<Models::LightPerspective>& lightPerspective
	) {
		model.innerConeAngle = component.innerConeAngle;
		model.outerConeAngle = component.outerConeAngle;
		model.constantAttenuation = component.constantAttenuation;
		model.linearAttenuation = component.linearAttenuation;
		model.quadraticAttenuation = component.quadraticAttenuation;

		model.lightStoreItemLocation = lightStoreItem.frameStoreItems[engineState.getFrameIndex()];
		model.spatialStoreItemLocation = spatialStoreItem.frameStoreItems[engineState.getFrameIndex()];
		model.lightPerspectiveStoreItemLocation = lightPerspective.frameStoreItems[engineState.getFrameIndex()];
	}

	// LightPerspectiveSystem::processDirtyItems() (generic over any entity
	// with LightPerspective + Spatial<Absolute> + Dirty<Spatial<Absolute>>)
	// already computes absoluteFront/view/perspective/shadow-map-rect every
	// frame from this entity's own rotation - see LightPerspectiveSystem.cpp.
	// Aiming itself is handle-driven now (see applySpotlightAim, called from
	// Root::renderGizmoGui only when the spotlight or its target is actually
	// dragged) - nothing else ever moves either of them, so there is nothing
	// left to poll for here. Stays as a deliberate no-op (not removed)
	// because Root's taskflow already calls it every frame.
	void SpotlightSystem::processDirtyItems() {}

	void SpotlightSystem::applySpotlightAim(entt::registry &registry, entt::entity, entt::entity handledEntity) {
		auto &spotlight = registry.get<Components::Spotlight>(handledEntity);
		if (spotlight.targetEntity == entt::null || !registry.valid(spotlight.targetEntity))
			return;
		auto &spatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(handledEntity);
		const auto &targetSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(spotlight.targetEntity);
		const glm::vec3 toTarget = glm::vec3(targetSpatial.position) - glm::vec3(spatial.position);
		if (glm::dot(toTarget, toTarget) < 1e-8f)
			return;

		const auto rotation = glm::rotation(GlmExtensions::front3, glm::normalize(toTarget));
		if (rotation == spatial.rotation)
			return;

		spatial.rotation = rotation;
		spatial.model = glm::translate(glm::identity<glm::mat4>(), glm::vec3(spatial.position)) *
			glm::toMat4(rotation) * glm::scale(glm::identity<glm::mat4>(), glm::vec3(spatial.scale));
		Spatials::Systems::SpatialSystem::makeDirty(registry, handledEntity);
	}

	entt::entity SpotlightSystem::createSpotlight() {
		auto spotlightEntity = registry.create();
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(
			spotlightEntity,
			glm::vec4{ 0.0f, 0.0f, 0.0f, 0.0f },
			glm::quat{ 1.0f, 0.0f, 0.0f, 0.0f },
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::identity<glm::mat4>());
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(
			spotlightEntity,
			glm::vec4{ 0.0f, 0.0f, 0.0f, 0.0f },
			glm::quat{ 1.0f, 0.0f, 0.0f, 0.0f },
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::identity<glm::mat4>());
		registry.emplace<Common::Components::Name>(spotlightEntity, "Spotlight");
		registry.emplace<Nodes::Components::Node>(spotlightEntity);

		const glm::vec4 color{ 256.0f, 256.0f, 256.0f, 1.0f };
		registry.emplace<Lights::Components::Light>(spotlightEntity, color, color, color);

		// Target: an independent, unparented entity this spotlight aims
		// itself at (see applySpotlightAim above) - deliberately not a
		// scene-graph child of the spotlight. Root::renderGizmoGui feeds an
		// entity's *local* Spatial.model straight into ImGuizmo::Manipulate
		// as if it were world space, which is only correct for unparented
		// entities; making the target a child would need that code taught
		// to round-trip through the parent's absolute transform for every
		// selectable entity, not just this one. Shows as a sibling row
		// rather than nested under the spotlight in the Entities panel as a
		// result - a known, accepted cosmetic limitation.
		constexpr float targetDistance = 2.0f;
		const glm::vec3 targetPosition = GlmExtensions::front3 * targetDistance;
		auto targetEntity = registry.create();
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(
			targetEntity,
			glm::vec4(targetPosition, 1.0f),
			glm::quat{ 1.0f, 0.0f, 0.0f, 0.0f },
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::translate(glm::identity<glm::mat4>(), targetPosition));
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(
			targetEntity,
			glm::vec4(targetPosition, 1.0f),
			glm::quat{ 1.0f, 0.0f, 0.0f, 0.0f },
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::translate(glm::identity<glm::mat4>(), targetPosition));
		registry.emplace<Common::Components::Name>(targetEntity, "Spotlight Target");
		registry.emplace<Nodes::Components::Node>(targetEntity);
		registry.emplace<Lights::Components::SpotlightTarget>(targetEntity);
		registry.emplace<Editors::Components::Handle>(targetEntity,
			Editors::Components::Handle{
				.handledEntity = spotlightEntity, .operation = ImGuizmo::OPERATION::TRANSLATE, .apply = &applySpotlightAim });

		const float innerConeAngle = glm::radians(20.0f);
		const float outerConeAngle = glm::radians(30.0f);
		registry.emplace<Lights::Components::Spotlight>(
			spotlightEntity, innerConeAngle, outerConeAngle, 1.0f, 1.0f, 1.0f, targetEntity);
		// TRANSLATE|SCALEU: translate moves the body (applySpotlightAim keeps
		// it aimed at the still-fixed target - see Root::renderGizmoGui's
		// generic Handle pass); SCALEU is the one remaining special case not
		// yet folded into the Handle model (see SpotlightSystem.hpp) - it
		// needs the manipulated scale *ratio*, not just "something changed",
		// so Root::renderGizmoGui still special-cases Spotlight for it
		// directly rather than through `apply`.
		registry.emplace<Editors::Components::Handle>(spotlightEntity,
			Editors::Components::Handle{ .handledEntity = spotlightEntity,
				.operation = ImGuizmo::OPERATION::TRANSLATE | ImGuizmo::OPERATION::SCALEU,
				.apply = &applySpotlightAim });

		registry.emplace<Lights::Components::LightPerspective>(spotlightEntity,
			Lights::Components::LightPerspective{
				.relativeFront = GlmExtensions::front,
				.relativeUp = GlmExtensions::up,
				.verticalFov = 2.0f * outerConeAngle,
				.aspectRatio = 1.0f,
				.near = 0.05f,
				.far = 64.0f,
			});

		return spotlightEntity;
	}
}
