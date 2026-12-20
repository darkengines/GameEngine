#include "HudRenderer.hpp"

#include <array>

#include "../../Graphics/Graphics.hpp"

namespace drk::Game::Renderers {
	HudRenderer::HudRenderer(const Devices::DeviceContext &deviceContext) : deviceContext(deviceContext) {
		vertexShaderModule = deviceContext.CreateShaderModule("shaders/spv/Hud.vert.spv");
		fragmentShaderModule = deviceContext.CreateShaderModule("shaders/spv/Hud.frag.spv");

		vk::PushConstantRange pushConstantRange{
			.stageFlags = vk::ShaderStageFlagBits::eVertex,
			.offset = 0,
			.size = sizeof(HudElement),
		};
		vk::PipelineLayoutCreateInfo pipelineLayoutCreateInfo{
			.setLayoutCount = 0,
			.pushConstantRangeCount = 1,
			.pPushConstantRanges = &pushConstantRange,
		};
		pipelineLayout = deviceContext.device.createPipelineLayout(pipelineLayoutCreateInfo);
	}

	HudRenderer::~HudRenderer() {
		destroyTarget();
		deviceContext.device.destroyPipelineLayout(pipelineLayout);
		deviceContext.device.destroyShaderModule(vertexShaderModule);
		deviceContext.device.destroyShaderModule(fragmentShaderModule);
	}

	void HudRenderer::destroyTarget() {
		for (const auto &framebuffer : framebuffers)
			deviceContext.device.destroyFramebuffer(framebuffer);
		framebuffers.clear();
		if (pipeline)
			deviceContext.device.destroyPipeline(pipeline);
		pipeline = nullptr;
		if (renderPass)
			deviceContext.device.destroyRenderPass(renderPass);
		renderPass = nullptr;
	}

	void HudRenderer::setTarget(const Devices::Swapchain &swapchain) {
		destroyTarget();
		targetExtent = vk::Extent2D{ swapchain.extent.width, swapchain.extent.height };

		// The scene pass leaves the image in ePresentSrcKHR; load it, draw the
		// overlay, and return it to ePresentSrcKHR for presentation.
		vk::AttachmentDescription colorAttachment{
			.format = swapchain.imageFormat,
			.samples = vk::SampleCountFlagBits::e1,
			.loadOp = vk::AttachmentLoadOp::eLoad,
			.storeOp = vk::AttachmentStoreOp::eStore,
			.stencilLoadOp = vk::AttachmentLoadOp::eDontCare,
			.stencilStoreOp = vk::AttachmentStoreOp::eDontCare,
			.initialLayout = vk::ImageLayout::ePresentSrcKHR,
			.finalLayout = vk::ImageLayout::ePresentSrcKHR,
		};
		vk::AttachmentReference colorAttachmentReference{
			.attachment = 0,
			.layout = vk::ImageLayout::eColorAttachmentOptimal,
		};
		vk::SubpassDescription subpass{
			.pipelineBindPoint = vk::PipelineBindPoint::eGraphics,
			.colorAttachmentCount = 1,
			.pColorAttachments = &colorAttachmentReference,
		};
		vk::SubpassDependency dependency{
			.srcSubpass = VK_SUBPASS_EXTERNAL,
			.dstSubpass = 0,
			.srcStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput,
			.dstStageMask = vk::PipelineStageFlagBits::eColorAttachmentOutput,
			.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite,
			.dstAccessMask = vk::AccessFlagBits::eColorAttachmentRead | vk::AccessFlagBits::eColorAttachmentWrite,
		};
		vk::RenderPassCreateInfo renderPassCreateInfo{
			.attachmentCount = 1,
			.pAttachments = &colorAttachment,
			.subpassCount = 1,
			.pSubpasses = &subpass,
			.dependencyCount = 1,
			.pDependencies = &dependency,
		};
		renderPass = deviceContext.device.createRenderPass(renderPassCreateInfo);

		framebuffers.reserve(swapchain.imageViews.size());
		for (const auto &imageView : swapchain.imageViews) {
			vk::FramebufferCreateInfo framebufferCreateInfo{
				.renderPass = renderPass,
				.attachmentCount = 1,
				.pAttachments = &imageView,
				.width = targetExtent.width,
				.height = targetExtent.height,
				.layers = 1,
			};
			framebuffers.push_back(deviceContext.device.createFramebuffer(framebufferCreateInfo));
		}

		std::array<vk::PipelineShaderStageCreateInfo, 2> shaderStages{
			vk::PipelineShaderStageCreateInfo{
				.stage = vk::ShaderStageFlagBits::eVertex, .module = vertexShaderModule, .pName = "main" },
			vk::PipelineShaderStageCreateInfo{
				.stage = vk::ShaderStageFlagBits::eFragment, .module = fragmentShaderModule, .pName = "main" },
		};

		vk::PipelineVertexInputStateCreateInfo vertexInputState{};
		vk::PipelineInputAssemblyStateCreateInfo inputAssemblyState{
			.topology = vk::PrimitiveTopology::eTriangleList,
		};

		vk::Viewport viewport;
		vk::Rect2D scissor;
		const auto viewportState =
			Graphics::Graphics::DefaultPipelineViewportStateCreateInfo(targetExtent, viewport, scissor);

		auto rasterizationState = Graphics::Graphics::DefaultPipelineRasterizationStateCreateInfo();
		rasterizationState.cullMode = vk::CullModeFlagBits::eNone;

		vk::PipelineMultisampleStateCreateInfo multisampleState{
			.rasterizationSamples = vk::SampleCountFlagBits::e1,
		};

		vk::PipelineDepthStencilStateCreateInfo depthStencilState{
			.depthTestEnable = VK_FALSE,
			.depthWriteEnable = VK_FALSE,
		};

		vk::PipelineColorBlendAttachmentState blendAttachment{
			.blendEnable = VK_TRUE,
			.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha,
			.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
			.colorBlendOp = vk::BlendOp::eAdd,
			.srcAlphaBlendFactor = vk::BlendFactor::eOne,
			.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
			.alphaBlendOp = vk::BlendOp::eAdd,
			.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
				vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA,
		};
		vk::PipelineColorBlendStateCreateInfo colorBlendState{
			.attachmentCount = 1,
			.pAttachments = &blendAttachment,
		};

		vk::GraphicsPipelineCreateInfo pipelineCreateInfo{
			.stageCount = static_cast<uint32_t>(shaderStages.size()),
			.pStages = shaderStages.data(),
			.pVertexInputState = &vertexInputState,
			.pInputAssemblyState = &inputAssemblyState,
			.pViewportState = &viewportState,
			.pRasterizationState = &rasterizationState,
			.pMultisampleState = &multisampleState,
			.pDepthStencilState = &depthStencilState,
			.pColorBlendState = &colorBlendState,
			.layout = pipelineLayout,
			.renderPass = renderPass,
			.subpass = 0,
		};
		const auto result = deviceContext.device.createGraphicsPipeline(VK_NULL_HANDLE, pipelineCreateInfo);
		pipeline = result.value;
	}

	void HudRenderer::render(uint32_t imageIndex, const vk::CommandBuffer &commandBuffer,
		std::span<const HudElement> elements) const {
		if (!pipeline || elements.empty())
			return;
		vk::RenderPassBeginInfo renderPassBeginInfo{
			.renderPass = renderPass,
			.framebuffer = framebuffers[imageIndex],
			.renderArea = { { 0, 0 }, targetExtent },
			.clearValueCount = 0,
		};
		commandBuffer.beginRenderPass(renderPassBeginInfo, vk::SubpassContents::eInline);
		commandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
		for (const auto &element : elements) {
			commandBuffer.pushConstants(
				pipelineLayout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(HudElement), &element);
			commandBuffer.draw(6, 1, 0, 0);
		}
		commandBuffer.endRenderPass();
	}
}  // namespace drk::Game::Renderers
