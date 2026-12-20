#include "LightGizmoSystem.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <cmath>
#include <glm/ext.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>

#include "../../Common/Components/Name.hpp"
#include "../../Lines/Components/Line.hpp"
#include "../../Materials/Components/Material.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../Components/DirectionalLight.hpp"
#include "../Components/LightGizmo.hpp"
#include "../Components/PointLight.hpp"
#include "../Components/Spotlight.hpp"

namespace drk::Lights::Editors {
	namespace {
		// Bright, uniform gold - deliberately not tinted per light color, so
		// every gizmo stays instantly legible regardless of what the light
		// actually looks like.
		constexpr glm::vec4 gizmoColor{ 1.0f, 0.78f, 0.0f, 1.0f };

		glm::mat4 composeModel(glm::vec3 position, glm::quat rotation, glm::vec3 scale) {
			return glm::translate(glm::identity<glm::mat4>(), position) * glm::toMat4(rotation) *
				glm::scale(glm::identity<glm::mat4>(), scale);
		}
	}  // namespace

	LightGizmoSystem::LightGizmoSystem(entt::registry &registry) : registry(registry) {
		materialEntity = registry.create();
		registry.emplace<Materials::Components::Material>(materialEntity,
			Materials::Components::Material{
				.baseColor = gizmoColor, .ambientColor = gizmoColor, .diffuseColor = gizmoColor,
				.specularColor = gizmoColor, .hasTransparency = false });
		registry.emplace<Common::Components::Name>(materialEntity, std::string("LightGizmoMaterial"));

		registry.on_destroy<Components::LightGizmo>().connect<&LightGizmoSystem::onGizmoDestroyed>(*this);
	}

	void LightGizmoSystem::onGizmoDestroyed(entt::registry &registry, entt::entity lightEntity) {
		const auto &gizmo = registry.get<Components::LightGizmo>(lightEntity);
		// The light's own Node.children still references these - left
		// unpruned, SpatialSystem::makeDirty's recursive walk (run on every
		// gizmo drag) hits a destroyed/stale entity on the very next
		// manipulation and crashes. Matters here specifically because a
		// spotlight/directional gizmo rebuilds mid-session (cone angle or
		// direction changed) - a point light's never does.
		if (auto *node = registry.try_get<Nodes::Components::Node>(lightEntity)) {
			for (auto lineEntity : gizmo.lineEntities)
				std::erase(node->children, lineEntity);
		}
		for (auto lineEntity : gizmo.lineEntities) {
			if (registry.valid(lineEntity))
				registry.destroy(lineEntity);
		}
	}

	entt::entity LightGizmoSystem::addLineSegment(entt::entity parentEntity, glm::vec3 start, glm::vec3 end) {
		const auto direction = end - start;
		const auto length = glm::length(direction);
		// glm::rotation degenerates for exactly-antiparallel vectors - not
		// reachable by any of this system's own gizmo geometry (see the
		// shapes below), so not guarded against here.
		const auto rotation =
			length > 1e-6f ? glm::rotation(glm::vec3(1.0f, 0.0f, 0.0f), direction / length) : glm::identity<glm::quat>();
		const auto scale = glm::vec3(length, 1.0f, 1.0f);
		const auto model = composeModel(start, rotation, scale);

		auto lineEntity = registry.create();
		// Absolute starts equal to local - corrected the same frame by
		// SpatialSystem::PropagateChanges once parented, same as
		// AssetManager::instantiate's bone instances.
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(
			lineEntity, glm::vec4(start, 1.0f), rotation, glm::vec4(scale, 0.0f), model);
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(
			lineEntity, glm::vec4(start, 1.0f), rotation, glm::vec4(scale, 0.0f), model);
		registry.emplace<Nodes::Components::Node>(lineEntity, Nodes::Components::Node{ .parent = parentEntity });
		registry.get<Nodes::Components::Node>(parentEntity).children.push_back(lineEntity);
		registry.emplace<Lines::Components::Line>(lineEntity, materialEntity);
		return lineEntity;
	}

	void LightGizmoSystem::addArrow(
		std::vector<entt::entity> &lineEntities, entt::entity parentEntity, glm::vec3 start, glm::vec3 end) {
		lineEntities.push_back(addLineSegment(parentEntity, start, end));

		const auto direction = end - start;
		const auto length = glm::length(direction);
		if (length < 1e-6f)
			return;
		const auto forward = direction / length;
		const auto reference = std::abs(forward.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
		const auto side = glm::normalize(glm::cross(forward, reference));
		const float barbLength = glm::min(length * 0.3f, 0.25f);
		const auto barbBase = end - forward * barbLength;
		lineEntities.push_back(addLineSegment(parentEntity, end, barbBase + side * barbLength * 0.6f));
		lineEntities.push_back(addLineSegment(parentEntity, end, barbBase - side * barbLength * 0.6f));
	}

	void LightGizmoSystem::buildPointLightGizmo(entt::entity lightEntity) {
		Components::LightGizmo gizmo;
		constexpr float innerGap = 0.15f;
		constexpr float radius = 0.6f;
		constexpr int rayCount = 8;
		for (int i = 0; i < rayCount; i++) {
			const float angle = glm::radians(360.0f / rayCount * static_cast<float>(i));
			const glm::vec3 direction(std::cos(angle), 0.0f, std::sin(angle));
			addArrow(gizmo.lineEntities, lightEntity, direction * innerGap, direction * radius);
		}
		addArrow(gizmo.lineEntities, lightEntity, glm::vec3(0.0f, innerGap, 0.0f), glm::vec3(0.0f, radius, 0.0f));
		addArrow(gizmo.lineEntities, lightEntity, glm::vec3(0.0f, -innerGap, 0.0f), glm::vec3(0.0f, -radius, 0.0f));
		registry.emplace_or_replace<Components::LightGizmo>(lightEntity, std::move(gizmo));
	}

	void LightGizmoSystem::buildSpotlightGizmo(entt::entity lightEntity, float outerConeAngle) {
		Components::LightGizmo gizmo;
		constexpr float coneLength = 2.0f;
		constexpr int segments = 8;
		const float radius = coneLength * std::tan(outerConeAngle);

		// Cone silhouette: apex-to-rim lines, local +Z forward (matches
		// createSpotlight's LightPerspective.relativeFront = GlmExtensions::front).
		std::vector<glm::vec3> rim(segments);
		for (int i = 0; i < segments; i++) {
			const float angle = glm::radians(360.0f / segments * static_cast<float>(i));
			rim[i] = glm::vec3(std::cos(angle) * radius, std::sin(angle) * radius, coneLength);
			gizmo.lineEntities.push_back(addLineSegment(lightEntity, glm::vec3(0.0f), rim[i]));
		}
		// A few short arrows continuing past the rim, matching the reference
		// image's under-cone arrows.
		for (int i = 0; i < 4; i++) {
			const auto &rimPoint = rim[i * (segments / 4)];
			const auto pastRim = rimPoint + glm::normalize(rimPoint) * 0.4f;
			addArrow(gizmo.lineEntities, lightEntity, rimPoint, pastRim);
		}

		gizmo.builtOuterConeAngle = outerConeAngle;
		registry.emplace_or_replace<Components::LightGizmo>(lightEntity, std::move(gizmo));
	}

	void LightGizmoSystem::buildDirectionalLightGizmo(entt::entity lightEntity, const glm::vec3 &direction) {
		Components::LightGizmo gizmo;
		const auto forward = glm::length(direction) > 1e-6f ? glm::normalize(direction) : glm::vec3(0.0f, -1.0f, 0.0f);
		const auto reference = std::abs(forward.y) < 0.99f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
		const auto side = glm::normalize(glm::cross(forward, reference));
		const auto up = glm::cross(side, forward);

		constexpr float arrowLength = 1.2f;
		constexpr float spacing = 0.5f;
		const glm::vec3 starts[3] = { -side * spacing, glm::vec3(0.0f), side * spacing + up * spacing * 0.5f };
		for (const auto &start : starts)
			addArrow(gizmo.lineEntities, lightEntity, start, start + forward * arrowLength);

		gizmo.builtDirection = direction;
		registry.emplace_or_replace<Components::LightGizmo>(lightEntity, std::move(gizmo));
	}

	void LightGizmoSystem::buildTargetGizmo(entt::entity targetEntity) {
		Components::LightGizmo gizmo;
		constexpr float radius = 0.15f;
		gizmo.lineEntities.push_back(addLineSegment(targetEntity, glm::vec3(-radius, 0.0f, 0.0f), glm::vec3(radius, 0.0f, 0.0f)));
		gizmo.lineEntities.push_back(addLineSegment(targetEntity, glm::vec3(0.0f, -radius, 0.0f), glm::vec3(0.0f, radius, 0.0f)));
		gizmo.lineEntities.push_back(addLineSegment(targetEntity, glm::vec3(0.0f, 0.0f, -radius), glm::vec3(0.0f, 0.0f, radius)));
		registry.emplace_or_replace<Components::LightGizmo>(targetEntity, std::move(gizmo));
	}

	void LightGizmoSystem::update() {
		registry.view<Components::PointLight>(entt::exclude<Components::LightGizmo>)
			.each([&](entt::entity lightEntity, const Components::PointLight &) { buildPointLightGizmo(lightEntity); });

		registry.view<Components::Spotlight>().each(
			[&](entt::entity lightEntity, const Components::Spotlight &spotlight) {
				const auto *gizmo = registry.try_get<Components::LightGizmo>(lightEntity);
				if (!gizmo || gizmo->builtOuterConeAngle != spotlight.outerConeAngle) {
					if (gizmo)
						registry.remove<Components::LightGizmo>(lightEntity);
					buildSpotlightGizmo(lightEntity, spotlight.outerConeAngle);
				}

				if (spotlight.targetEntity != entt::null && registry.valid(spotlight.targetEntity) &&
					!registry.all_of<Components::LightGizmo>(spotlight.targetEntity))
					buildTargetGizmo(spotlight.targetEntity);
			});

		registry.view<Components::DirectionalLight>().each(
			[&](entt::entity lightEntity, const Components::DirectionalLight &directionalLight) {
				const auto *gizmo = registry.try_get<Components::LightGizmo>(lightEntity);
				if (!gizmo || gizmo->builtDirection != directionalLight.direction) {
					if (gizmo)
						registry.remove<Components::LightGizmo>(lightEntity);
					buildDirectionalLightGizmo(lightEntity, directionalLight.direction);
				}

				if (directionalLight.targetEntity != entt::null && registry.valid(directionalLight.targetEntity) &&
					!registry.all_of<Components::LightGizmo>(directionalLight.targetEntity))
					buildTargetGizmo(directionalLight.targetEntity);
			});
	}
}  // namespace drk::Lights::Editors
