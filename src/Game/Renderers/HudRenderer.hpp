#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <glm/glm.hpp>
#include <span>
#include <vector>
#include <vulkan/vulkan.hpp>

#include "../../Devices/DeviceContext.hpp"
#include "../../Devices/Swapchain.hpp"

namespace drk::Game::Renderers {
	// One HUD primitive, matching the Hud.vert push constant block.
	// Coordinates are Vulkan NDC (x right, y down), sizes are half extents.
	struct HudElement {
		glm::vec2 center{ 0.0f };
		glm::vec2 halfSize{ 0.0f };
		glm::vec4 color{ 1.0f };
		float circle = 0.0f;
		float padding[3]{};
	};

	// Dedicated 2D overlay pass: loads the already-presented-layout swapchain
	// image after the scene pass, draws alpha-blended screen-space quads/discs
	// (no depth, no lighting, no shadow interaction), hands it back for present.
	class HudRenderer {
		public:
			explicit HudRenderer(const Devices::DeviceContext &deviceContext);
			~HudRenderer();
			// (Re)creates the render pass, pipeline and framebuffers for the
			// current swapchain; call at startup and after swapchain recreation.
			void setTarget(const Devices::Swapchain &swapchain);
			void render(uint32_t imageIndex, const vk::CommandBuffer &commandBuffer,
				std::span<const HudElement> elements) const;

		protected:
			const Devices::DeviceContext &deviceContext;
			vk::ShaderModule vertexShaderModule;
			vk::ShaderModule fragmentShaderModule;
			vk::PipelineLayout pipelineLayout;
			vk::RenderPass renderPass;
			vk::Pipeline pipeline;
			std::vector<vk::Framebuffer> framebuffers;
			vk::Extent2D targetExtent;

			void destroyTarget();
	};
}  // namespace drk::Game::Renderers
