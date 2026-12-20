
#pragma once
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include <imgui.h>
#include <vector>

#include "../Components/DirectionalLight.hpp"
#include "../Components/Light.hpp"
#include "../Components/LightPerspective.hpp"
#include "../Components/Spotlight.hpp"

namespace drk::Lights::Editors {
	class LightEditor {
		public:
			static bool Light(Components::Light& light);
			// lightPerspective's verticalFov is kept in sync with
			// outerConeAngle here (same relationship
			// Root::renderGizmoGui's cone-radius handle maintains) so
			// editing either way never desyncs the shadow frustum from the
			// visible cone.
			static bool Spotlight(Components::Spotlight& spotlight, Components::LightPerspective& lightPerspective);
			static bool DirectionalLight(Components::DirectionalLight& directionalLight);
	};
}