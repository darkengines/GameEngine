#pragma once

#include <array>
#include <functional>

#include "../../Devices/DeviceContext.hpp"
#include "../../Devices/Texture.hpp"
#include "../../Engine/DescriptorSetLayouts.hpp"
#include "../../Engine/EngineState.hpp"
#include "../../Pipelines/GraphicsPipeline.hpp"

namespace drk::Skyboxes::Pipelines {
	// Renders the active skybox cubemap as a fullscreen triangle (no vertex or
	// index buffer - geometry comes from gl_VertexIndex), depth-tested with
	// LEQUAL and no depth write. Draw it *after* opaque geometry: it then only
	// shades pixels the opaque pass left at the far plane, so there is zero
	// overdraw cost on anything the skybox is occluded by.
	class SkyboxPipeline : public drk::Pipelines::GraphicsPipeline {
		public:
			SkyboxPipeline(const Devices::DeviceContext &deviceContext,
				Engine::EngineState &engineState,
				const Engine::DescriptorSetLayouts &descriptorSetLayouts);
			~SkyboxPipeline();

			void bind(const vk::CommandBuffer &commandBuffer) override;
			void destroyPipeline() override;
			void configure(std::function<void(vk::GraphicsPipelineCreateInfo &)> configure) override;
			// Skybox draws are not ECS entities (a single global fullscreen
			// pass, never dispatched through Draws::SceneDraw) - unreachable.
			Draws::Components::DrawVertexBufferInfo getBufferInfo(
				const entt::registry &registry, entt::entity drawEntity) const override;

			// Writes the cubemap into the dedicated skybox descriptor binding
			// and takes ownership of it - the image/view/allocation are
			// destroyed in ~SkyboxPipeline().
			void setTexture(Devices::Texture texture);
			bool hasTexture() const { return textureSet; }
			// No vertex/index buffer: a plain 3-vertex draw.
			void draw(const vk::CommandBuffer &commandBuffer) const;

		protected:
			const Devices::DeviceContext &deviceContext;
			Engine::EngineState &engineState;
			// Compact 3-set layout (this pipeline has no per-instance draw
			// data, so it skips the "draw SSBO" set every other pipeline has):
			// 0 = textures (bindless array + the skybox binding), 1 = global
			// UBO, 2 = store (for the camera SSBO lookup).
			std::array<vk::DescriptorSetLayout, 3> descriptorSetLayouts;
			vk::PipelineLayout pipelineLayout;
			vk::ShaderModule vertexShaderModule;
			vk::ShaderModule fragmentShaderModule;
			vk::Pipeline pipeline;
			bool textureSet = false;
			// Owned once setTexture() is called - destroyed in ~SkyboxPipeline().
			Devices::Texture skyboxTexture{};

			static vk::PipelineLayout createPipelineLayout(
				const Devices::DeviceContext &deviceContext, const std::array<vk::DescriptorSetLayout, 3> &descriptorSetLayouts);
			void createShaderModules();
			void destroyShaderModules();
			void createPipeline(const vk::GraphicsPipelineCreateInfo &graphicsPipelineCreateInfo);
	};
}  // namespace drk::Skyboxes::Pipelines
