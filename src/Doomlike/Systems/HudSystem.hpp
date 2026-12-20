#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <vector>
#include <vulkan/vulkan.hpp>

#include "../../Engine/EngineState.hpp"
#include "../../Graphics/Systems/GpuStatsSystem.hpp"
#include "../../Game/Renderers/HudRenderer.hpp"
#include "PlayerSystem.hpp"

namespace drk::Game::Systems {
	// Builds the screen-space HUD element list (crosshair, health bar, weapon
	// chip, GPU-stats readout) from gameplay state; drawn by HudRenderer's
	// dedicated 2D pass.
	class HudSystem {
		public:
			HudSystem(entt::registry &registry, PlayerSystem &playerSystem, Graphics::Systems::GpuStatsSystem &gpuStatsSystem);
			const std::vector<Renderers::HudElement> &buildElements(vk::Extent2D extent);

		protected:
			entt::registry &registry;
			PlayerSystem &playerSystem;
			Graphics::Systems::GpuStatsSystem &gpuStatsSystem;
			std::vector<Renderers::HudElement> elements;

			// Top-right GPU-stats readout: drkgame has no text-rendering
			// primitive, so numbers are drawn as tiny bitmap-digit quads (see
			// HudSystem.cpp) instead of extending into a full font renderer.
			void appendGpuStats(float width, float height);
	};
}  // namespace drk::Game::Systems
