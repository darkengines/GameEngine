#include "DirectionalLightSystem.hpp"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/ext.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "../../Cameras/Components/Camera.hpp"
#include "../../Common/Components/Name.hpp"
#include "../../Editors/Components/Handle.hpp"
#include "../../GlmExtensions.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../Components/Light.hpp"
#include "../Components/LightPerspective.hpp"
#include "../Components/LightPerspectiveCollection.hpp"
#include "../Models/LightPerspective.hpp"

namespace drk::Lights::Systems {
	DirectionalLightSystem::DirectionalLightSystem(
		const Devices::DeviceContext& deviceContext,
		Engine::EngineState& engineState,
		entt::registry& registry,
		ShadowMappingSystem& shadowMappingSystem
	) : StorageSystem(engineState, registry),
		deviceContext(deviceContext),
		shadowMappingSystem(shadowMappingSystem) {}

	void DirectionalLightSystem::update(
		Models::DirectionalLight& model,
		const Components::DirectionalLight& directionalLight,
		const Stores::StoreItem<Models::Light>& lightStoreItem,
		const Stores::StoreItem<Spatials::Models::Spatial>& spatialStoreItem
	) {
		auto frameIndex = engineState.getFrameIndex();
		model.lightStoreItemLocation = lightStoreItem.frameStoreItems[frameIndex];
		model.spatialStoreItemLocation = spatialStoreItem.frameStoreItems[frameIndex];
		model.cascadeSplits = directionalLight.splitDepths;

		uint32_t count = 0;
		for (uint32_t cascadeIndex = 0; cascadeIndex < Components::DirectionalLight::cascadeCount; cascadeIndex++) {
			auto cascadeEntity = directionalLight.cascades[cascadeIndex];
			if (cascadeEntity == entt::null ||
				!registry.all_of<Stores::StoreItem<Models::LightPerspective>>(cascadeEntity))
				break;
			const auto& cascadeStoreItem = registry.get<Stores::StoreItem<Models::LightPerspective>>(cascadeEntity);
			model.cascadeStoreItemLocations[count] = cascadeStoreItem.frameStoreItems[frameIndex];
			count++;
		}
		model.cascadeCount = count;
	}

	void DirectionalLightSystem::ensureCascades(
		entt::entity lightEntity,
		Components::DirectionalLight& directionalLight
	) {
		if (directionalLight.cascades[0] != entt::null)
			return;
		std::vector<entt::entity> cascadeEntities;
		cascadeEntities.reserve(Components::DirectionalLight::cascadeCount);
		for (uint32_t cascadeIndex = 0; cascadeIndex < Components::DirectionalLight::cascadeCount; cascadeIndex++) {
			auto cascadeEntity = registry.create();
			registry.emplace<Components::LightPerspective>(cascadeEntity,
				Components::LightPerspective{
					.relativeFront = glm::vec4(directionalLight.direction, 0.0f),
					.relativeUp = GlmExtensions::up,
				});
			directionalLight.cascades[cascadeIndex] = cascadeEntity;
			cascadeEntities.push_back(cascadeEntity);
		}
		registry.emplace_or_replace<Components::LightPerspectiveCollection>(lightEntity, std::move(cascadeEntities));
	}

	void DirectionalLightSystem::processDirtyItems() {
		auto cameraEntity = engineState.cameraEntity;
		if (!registry.valid(cameraEntity) || !registry.all_of<Cameras::Components::Camera>(cameraEntity))
			return;
		const auto& camera = registry.get<Cameras::Components::Camera>(cameraEntity);
		const auto& cameraSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(cameraEntity);

		// World-space camera basis, matching CameraSystem's own view math.
		const glm::vec3 cameraPosition = glm::vec3(cameraSpatial.model * glm::vec4(camera.position, 1.0f));
		const glm::vec3 cameraFront = glm::normalize(glm::vec3(cameraSpatial.model * glm::vec4(camera.front, 0.0f)));
		glm::vec3 cameraUp = glm::normalize(glm::vec3(cameraSpatial.model * glm::vec4(camera.up, 0.0f)));
		const glm::vec3 cameraRight = glm::normalize(glm::cross(cameraFront, cameraUp));
		cameraUp = glm::normalize(glm::cross(cameraRight, cameraFront));

		auto lightView = registry.view<Components::DirectionalLight>();
		lightView.each([&](entt::entity lightEntity, Components::DirectionalLight& directionalLight) {
			ensureCascades(lightEntity, directionalLight);

			const glm::vec3 direction = glm::normalize(directionalLight.direction);
			const glm::vec3 lightUp =
				std::abs(direction.y) > 0.99f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::vec3(0.0f, 1.0f, 0.0f);

			const float nearClip = std::max(camera.near, 0.05f);
			const float range = std::max(std::min(directionalLight.shadowRange, camera.far), nearClip + 1.0f);
			const float tanHalfFov = std::tan(camera.verticalFov * 0.5f);

			constexpr auto cascadeCount = Components::DirectionalLight::cascadeCount;
			std::array<float, cascadeCount + 1> splits{};
			splits[0] = nearClip;
			for (uint32_t splitIndex = 1; splitIndex <= cascadeCount; splitIndex++) {
				const float progress = static_cast<float>(splitIndex) / static_cast<float>(cascadeCount);
				const float logarithmicSplit = nearClip * std::pow(range / nearClip, progress);
				const float linearSplit = nearClip + (range - nearClip) * progress;
				splits[splitIndex] = glm::mix(linearSplit, logarithmicSplit, directionalLight.splitLambda);
			}
			directionalLight.splitDepths = { splits[1], splits[2], splits[3], splits[4] };

			// Fixed-orientation light frame used for texel snapping.
			const glm::mat4 lightSpace = glm::lookAt(glm::vec3(0.0f), direction, lightUp);
			const glm::mat4 lightSpaceInverse = glm::inverse(lightSpace);

			for (uint32_t cascadeIndex = 0; cascadeIndex < cascadeCount; cascadeIndex++) {
				auto cascadeEntity = directionalLight.cascades[cascadeIndex];
				auto& lightPerspective = registry.get<Components::LightPerspective>(cascadeEntity);
				if (lightPerspective.shadowMapRect.extent.width == 0) {
					auto allocation =
						shadowMappingSystem.shadowMapAllocator.allocate({ cascadeResolution, cascadeResolution });
					lightPerspective.shadowMapRect = allocation.scissor;
				}

				// Bounding sphere of the frustum slice: its radius is invariant
				// under camera rotation, which (with texel snapping below)
				// keeps the shadow texels stationary while looking around.
				glm::vec3 corners[8];
				int cornerCount = 0;
				for (const float depth : { splits[cascadeIndex], splits[cascadeIndex + 1] }) {
					const float halfHeight = tanHalfFov * depth;
					const float halfWidth = halfHeight * camera.aspectRatio;
					const glm::vec3 sliceCenter = cameraPosition + cameraFront * depth;
					corners[cornerCount++] = sliceCenter + cameraRight * halfWidth + cameraUp * halfHeight;
					corners[cornerCount++] = sliceCenter - cameraRight * halfWidth + cameraUp * halfHeight;
					corners[cornerCount++] = sliceCenter + cameraRight * halfWidth - cameraUp * halfHeight;
					corners[cornerCount++] = sliceCenter - cameraRight * halfWidth - cameraUp * halfHeight;
				}
				glm::vec3 center(0.0f);
				for (const auto& corner : corners)
					center += corner;
				center /= 8.0f;
				float radius = 0.0f;
				for (const auto& corner : corners)
					radius = std::max(radius, glm::distance(center, corner));
				radius = std::ceil(radius * 16.0f) / 16.0f;

				// Snap the ortho window to shadow-texel increments.
				const float texelSize = (2.0f * radius) / static_cast<float>(cascadeResolution);
				glm::vec3 centerLightSpace = glm::vec3(lightSpace * glm::vec4(center, 1.0f));
				centerLightSpace.x = std::floor(centerLightSpace.x / texelSize) * texelSize;
				centerLightSpace.y = std::floor(centerLightSpace.y / texelSize) * texelSize;
				center = glm::vec3(lightSpaceInverse * glm::vec4(centerLightSpace, 1.0f));

				// Pull the near plane back so casters outside the slice
				// (a roof above the play area) still occlude it.
				const float backstop = 40.0f;
				lightPerspective.view = glm::lookAt(center - direction * (radius + backstop), center, lightUp);
				lightPerspective.perspective =
					glm::orthoZO(-radius, radius, -radius, radius, 0.0f, 2.0f * radius + backstop);
				lightPerspective.perspective[1][1] *= -1.0f;
				lightPerspective.absoluteFront = glm::vec4(direction, 0.0f);
				lightPerspective.absoluteUp = glm::vec4(lightUp, 0.0f);
				lightPerspective.near = 0.0f;
				lightPerspective.far = 2.0f * radius + backstop;
				lightPerspective.aspectRatio = 1.0f;
				lightPerspective.verticalFov = 0.0f;

				registry.emplace_or_replace<Graphics::SynchronizationState<Models::LightPerspective>>(
					cascadeEntity, static_cast<uint32_t>(engineState.getFrameCount()));
			}
			registry.emplace_or_replace<Graphics::SynchronizationState<Models::DirectionalLight>>(
				lightEntity, static_cast<uint32_t>(engineState.getFrameCount()));
		});
	}

	entt::entity DirectionalLightSystem::createDirectionalLight(glm::vec3 direction, glm::vec3 color, glm::vec3 position) {
		auto lightEntity = registry.create();
		const auto normalizedDirection = glm::normalize(direction);
		// Spatial.rotation is unused for directional lighting - direction is
		// its own field, read directly by processDirtyItems/the shader, and
		// now derived purely from position<->target (applyDirectionalAim),
		// never from rotation - so this stays identity, same as any other
		// unparented entity with no reason to be rotated.
		const auto model = glm::translate(glm::identity<glm::mat4>(), position);
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(lightEntity,
			glm::vec4(position, 1.0f),
			glm::identity<glm::quat>(),
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			model);
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(lightEntity,
			glm::vec4(position, 1.0f),
			glm::identity<glm::quat>(),
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			model);
		registry.emplace<Components::Light>(lightEntity,
			glm::vec4{ color * 0.05f, 1.0f },
			glm::vec4{ color, 1.0f },
			glm::vec4{ color, 1.0f });
		registry.emplace<Common::Components::Name>(lightEntity, "DirectionalLight");
		registry.emplace<Nodes::Components::Node>(lightEntity);

		// Target: an independent, unparented entity this light aims itself
		// at (see applyDirectionalAim) - same reasoning as SpotlightSystem's
		// target (not a scene-graph child; Root::renderGizmoGui manipulates
		// an entity's *local* Spatial.model as if it were world space, only
		// correct for unparented entities).
		constexpr float targetDistance = 2.0f;
		const glm::vec3 targetPosition = position + normalizedDirection * targetDistance;
		auto targetEntity = registry.create();
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(targetEntity,
			glm::vec4(targetPosition, 1.0f),
			glm::identity<glm::quat>(),
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::translate(glm::identity<glm::mat4>(), targetPosition));
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(targetEntity,
			glm::vec4(targetPosition, 1.0f),
			glm::identity<glm::quat>(),
			glm::vec4{ 1.0f, 1.0f, 1.0f, 0.0f },
			glm::translate(glm::identity<glm::mat4>(), targetPosition));
		registry.emplace<Common::Components::Name>(targetEntity, "Directional Light Target");
		registry.emplace<Nodes::Components::Node>(targetEntity);
		registry.emplace<Editors::Components::Handle>(targetEntity,
			Editors::Components::Handle{
				.handledEntity = lightEntity, .operation = ImGuizmo::OPERATION::TRANSLATE, .apply = &applyDirectionalAim });

		Components::DirectionalLight directionalLight;
		directionalLight.direction = normalizedDirection;
		directionalLight.targetEntity = targetEntity;
		registry.emplace<Components::DirectionalLight>(lightEntity, directionalLight);
		registry.emplace<Editors::Components::Handle>(lightEntity,
			Editors::Components::Handle{
				.handledEntity = lightEntity, .operation = ImGuizmo::OPERATION::TRANSLATE, .apply = &applyDirectionalAim });
		ensureCascades(lightEntity, registry.get<Components::DirectionalLight>(lightEntity));

		return lightEntity;
	}

	void DirectionalLightSystem::applyDirectionalAim(entt::registry &registry, entt::entity, entt::entity handledEntity) {
		auto &directionalLight = registry.get<Components::DirectionalLight>(handledEntity);
		if (directionalLight.targetEntity == entt::null || !registry.valid(directionalLight.targetEntity))
			return;
		const auto &spatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(handledEntity);
		const auto &targetSpatial =
			registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(directionalLight.targetEntity);
		const glm::vec3 toTarget = glm::vec3(targetSpatial.position) - glm::vec3(spatial.position);
		if (glm::dot(toTarget, toTarget) < 1e-8f)
			return;
		directionalLight.direction = glm::normalize(toTarget);
	}
}  // namespace drk::Lights::Systems
