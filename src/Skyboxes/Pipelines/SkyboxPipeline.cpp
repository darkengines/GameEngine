#include "SkyboxPipeline.hpp"

#include "../../Graphics/Graphics.hpp"

namespace drk::Skyboxes::Pipelines {
	SkyboxPipeline::SkyboxPipeline(const Devices::DeviceContext &deviceContext,
		Engine::EngineState &engineState,
		const Engine::DescriptorSetLayouts &descriptorSetLayouts)
		: deviceContext(deviceContext),
		  descriptorSetLayouts{ descriptorSetLayouts.textureDescriptorSetLayout,
			  descriptorSetLayouts.globalDescriptorSetLayout,
			  descriptorSetLayouts.storeDescriptorSetLayout },
		  pipelineLayout(createPipelineLayout(deviceContext, this->descriptorSetLayouts)),
		  engineState(engineState) {
		createShaderModules();
	}

	SkyboxPipeline::~SkyboxPipeline() {
		if (pipeline)
			deviceContext.device.destroyPipeline(pipeline);
		destroyShaderModules();
		deviceContext.device.destroyPipelineLayout(pipelineLayout);
		if (textureSet)
			deviceContext.destroyTexture(skyboxTexture);
	}

	void SkyboxPipeline::destroyShaderModules() {
		deviceContext.device.destroyShaderModule(fragmentShaderModule);
		deviceContext.device.destroyShaderModule(vertexShaderModule);
	}

	void SkyboxPipeline::createShaderModules() {
		vertexShaderModule = deviceContext.CreateShaderModule("shaders/spv/Skybox.vert.spv");
		fragmentShaderModule = deviceContext.CreateShaderModule("shaders/spv/Skybox.frag.spv");
	}

	void SkyboxPipeline::createPipeline(const vk::GraphicsPipelineCreateInfo &graphicsPipelineCreateInfo) {
		auto result = deviceContext.device.createGraphicsPipeline(VK_NULL_HANDLE, graphicsPipelineCreateInfo);
		if ((VkResult)result.result != VK_SUCCESS)
			throw std::runtime_error("Failed to create skybox pipeline.");
		pipeline = result.value;
	}

	void SkyboxPipeline::destroyPipeline() {
		if (pipeline)
			deviceContext.device.destroyPipeline(pipeline);
		pipeline = nullptr;
	}

	Draws::Components::DrawVertexBufferInfo SkyboxPipeline::getBufferInfo(
		const entt::registry &registry, entt::entity drawEntity) const {
		throw std::logic_error(
			"SkyboxPipeline is drawn directly by SceneRenderer, never dispatched through Draws::SceneDraw.");
	}

	void SkyboxPipeline::configure(std::function<void(vk::GraphicsPipelineCreateInfo &)> configuration) {
		vk::PipelineShaderStageCreateInfo vertexStage{
			.stage = vk::ShaderStageFlagBits::eVertex, .module = vertexShaderModule, .pName = "main"
		};
		vk::PipelineShaderStageCreateInfo fragmentStage{
			.stage = vk::ShaderStageFlagBits::eFragment, .module = fragmentShaderModule, .pName = "main"
		};
		std::array<vk::PipelineShaderStageCreateInfo, 2> stages{ vertexStage, fragmentStage };

		// No vertex buffer: the fullscreen triangle comes from gl_VertexIndex.
		vk::PipelineVertexInputStateCreateInfo vertexInputState{};
		const auto &inputAssemblyState = Graphics::Graphics::DefaultPipelineInputAssemblyStateCreateInfo();

		vk::Viewport viewport;
		vk::Rect2D scissor;
		const auto &viewportState =
			Graphics::Graphics::DefaultPipelineViewportStateCreateInfo({ 1024u, 768u }, viewport, scissor);

		auto rasterizationState = Graphics::Graphics::DefaultPipelineRasterizationStateCreateInfo();
		// The oversized triangle's winding in screen space is not worth
		// reasoning about for a single draw call - just don't cull it.
		rasterizationState.cullMode = vk::CullModeFlagBits::eNone;

		auto multisampleState = Graphics::Graphics::DefaultPipelineMultisampleStateCreateInfo();
		//TODO: Use configurable sample count (matches the main pass's).
		multisampleState.rasterizationSamples = vk::SampleCountFlagBits::e8;

		vk::PipelineColorBlendAttachmentState colorBlendAttachmentState;
		const auto &colorBlendState =
			Graphics::Graphics::DefaultPipelineColorBlendStateCreateInfo(colorBlendAttachmentState);

		// LEQUAL + no write: the vertex shader pins depth to the far plane, so
		// this only passes (and only shades) pixels the opaque pass left
		// untouched - zero overdraw on anything the sky is occluded by.
		vk::PipelineDepthStencilStateCreateInfo depthStencilState{
			.depthTestEnable = true,
			.depthWriteEnable = false,
			.depthCompareOp = vk::CompareOp::eLessOrEqual,
		};

		vk::GraphicsPipelineCreateInfo graphicsPipelineCreateInfo{
			.stageCount = static_cast<uint32_t>(stages.size()),
			.pStages = stages.data(),
			.pVertexInputState = &vertexInputState,
			.pInputAssemblyState = &inputAssemblyState,
			.pViewportState = &viewportState,
			.pRasterizationState = &rasterizationState,
			.pMultisampleState = &multisampleState,
			.pDepthStencilState = &depthStencilState,
			.pColorBlendState = &colorBlendState,
			.layout = pipelineLayout,
		};

		configuration(graphicsPipelineCreateInfo);
		createPipeline(graphicsPipelineCreateInfo);
	}

	vk::PipelineLayout SkyboxPipeline::createPipelineLayout(
		const Devices::DeviceContext &deviceContext, const std::array<vk::DescriptorSetLayout, 3> &descriptorSetLayouts) {
		vk::PipelineLayoutCreateInfo pipelineLayoutCreateInfo{
			.setLayoutCount = static_cast<uint32_t>(descriptorSetLayouts.size()),
			.pSetLayouts = descriptorSetLayouts.data(),
		};
		return deviceContext.device.createPipelineLayout(pipelineLayoutCreateInfo);
	}

	void SkyboxPipeline::bind(const vk::CommandBuffer &commandBuffer) {
		auto &frameState = engineState.getCurrentFrameState();
		std::array<vk::DescriptorSet, 3> descriptorSets{
			engineState.textureDescriptorSet, frameState.globalDescriptorSet, frameState.storeDescriptorSet
		};
		commandBuffer.bindDescriptorSets(vk::PipelineBindPoint::eGraphics,
			pipelineLayout,
			0,
			static_cast<uint32_t>(descriptorSets.size()),
			descriptorSets.data(),
			0,
			nullptr);
		commandBuffer.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline);
	}

	void SkyboxPipeline::draw(const vk::CommandBuffer &commandBuffer) const { commandBuffer.draw(3, 1, 0, 0); }

	void SkyboxPipeline::setTexture(Devices::Texture texture) {
		// Replacing an already-set skybox (the editor's Skybox panel does
		// this at runtime): in-flight frames may still be sampling the old
		// cubemap through the descriptor updated below, so drain the GPU
		// before destroying it. A one-frame hitch on an explicit user action,
		// not a per-frame cost.
		if (textureSet) {
			deviceContext.device.waitIdle();
			deviceContext.destroyTexture(skyboxTexture);
		}

		vk::DescriptorImageInfo descriptorImageInfo{
			.sampler = engineState.GetDefaultTextureSampler(),
			.imageView = texture.imageView,
			.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal,
		};
		vk::WriteDescriptorSet write{
			.dstSet = engineState.textureDescriptorSet,
			.dstBinding = 1,
			.dstArrayElement = 0,
			.descriptorCount = 1,
			.descriptorType = vk::DescriptorType::eCombinedImageSampler,
			.pImageInfo = &descriptorImageInfo,
		};
		deviceContext.device.updateDescriptorSets({ write }, {});
		skyboxTexture = texture;
		textureSet = true;
	}
}  // namespace drk::Skyboxes::Pipelines
