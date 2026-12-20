#include "LightEditor.hpp"

#include "../../GlmExtensions.hpp"

namespace drk::Lights::Editors {

	bool LightEditor::Light(Lights::Components::Light& light) {
		bool hasChanged = ImGui::ColorEdit3("Ambient color", glm::value_ptr(light.ambientColor), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
		hasChanged |= ImGui::ColorEdit3("Diffuse color", glm::value_ptr(light.diffuseColor), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
		hasChanged |= ImGui::ColorEdit3("Specular color", glm::value_ptr(light.specularColor), ImGuiColorEditFlags_HDR | ImGuiColorEditFlags_Float);
		return hasChanged;
	}

	bool LightEditor::Spotlight(
		Lights::Components::Spotlight& spotlight, Lights::Components::LightPerspective& lightPerspective) {
		bool hasChanged = false;
		float innerDegrees = glm::degrees(spotlight.innerConeAngle);
		if (ImGui::SliderFloat("Inner cone angle", &innerDegrees, 1.0f, 85.0f, "%.1f deg")) {
			spotlight.innerConeAngle = glm::clamp(glm::radians(innerDegrees), glm::radians(1.0f), spotlight.outerConeAngle);
			hasChanged = true;
		}
		float outerDegrees = glm::degrees(spotlight.outerConeAngle);
		if (ImGui::SliderFloat("Outer cone angle", &outerDegrees, 1.0f, 85.0f, "%.1f deg")) {
			spotlight.outerConeAngle = glm::clamp(glm::radians(outerDegrees), spotlight.innerConeAngle, glm::radians(85.0f));
			hasChanged = true;
		}
		if (hasChanged)
			lightPerspective.verticalFov = 2.0f * spotlight.outerConeAngle;
		return hasChanged;
	}

	bool LightEditor::DirectionalLight(Lights::Components::DirectionalLight& directionalLight) {
		// direction itself isn't exposed here - it's driven by the target
		// entity (DirectionalLightSystem::applyDirectionalAim), same as a
		// spotlight's aim; shown read-only so it's still visible at a
		// glance.
		ImGui::Text("Direction: %.2f, %.2f, %.2f", directionalLight.direction.x, directionalLight.direction.y,
			directionalLight.direction.z);
		bool hasChanged = ImGui::SliderFloat("Shadow range", &directionalLight.shadowRange, 8.0f, 256.0f, "%.0f");
		hasChanged |= ImGui::SliderFloat("Cascade split bias", &directionalLight.splitLambda, 0.0f, 1.0f, "%.2f");
		return hasChanged;
	}
}  // namespace drk::Lights::Editors