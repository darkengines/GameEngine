#include "DescriptorSetLayouts.hpp"

#include <array>

namespace drk::Engine {

	vk::DescriptorSetLayout
	DescriptorSetLayouts::CreateEmptyDescriptorSetLayout(Engine::DescriptorSetLayoutCache& descriptorSetLayoutCache) {
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {};
		return descriptorSetLayoutCache.get(descriptorSetLayoutCreateInfo);
	}
	vk::DescriptorSetLayout
	DescriptorSetLayouts::CreateGlobalDescriptorSetLayout(DescriptorSetLayoutCache& descriptorSetLayoutCache) {
		vk::DescriptorSetLayoutBinding binding = {
			.binding = 0,
			.descriptorType = vk::DescriptorType::eUniformBuffer,
			.descriptorCount = 1,
			.stageFlags = vk::ShaderStageFlagBits::eAll
		};
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {
			.bindingCount = 1,
			.pBindings = &binding,
		};
		return descriptorSetLayoutCache.get(descriptorSetLayoutCreateInfo);
	}

	vk::DescriptorSetLayout
	DescriptorSetLayouts::CreateStoreDescriptorSetLayout(DescriptorSetLayoutCache& descriptorSetLayoutCache) {

		auto bindFlags =
			vk::DescriptorBindingFlagBitsEXT::ePartiallyBound | vk::DescriptorBindingFlagBitsEXT::eUpdateAfterBind;

		vk::DescriptorSetLayoutBindingFlagsCreateInfoEXT extendedInfo = {
			.bindingCount = 1u,
			.pBindingFlags = &bindFlags
		};

		vk::DescriptorSetLayoutBinding binding = {
			.binding = 0,
			.descriptorType = vk::DescriptorType::eStorageBuffer,
			.descriptorCount = 64,
			.stageFlags = vk::ShaderStageFlagBits::eAll
		};
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {
			.pNext = &extendedInfo,
			.flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
			.bindingCount = 1,
			.pBindings = &binding,
		};

		return descriptorSetLayoutCache.get(descriptorSetLayoutCreateInfo);
	}

	vk::DescriptorSetLayout
	DescriptorSetLayouts::CreateTextureDescriptorSetLayout(DescriptorSetLayoutCache& descriptorSetLayoutCache) {

		std::array<vk::DescriptorBindingFlagsEXT, 2> bindFlags = {
			vk::DescriptorBindingFlagBitsEXT::ePartiallyBound | vk::DescriptorBindingFlagBitsEXT::eUpdateAfterBind,
			vk::DescriptorBindingFlagBitsEXT::ePartiallyBound | vk::DescriptorBindingFlagBitsEXT::eUpdateAfterBind,
		};

		vk::DescriptorSetLayoutBindingFlagsCreateInfoEXT extendedInfo = {
			.bindingCount = static_cast<uint32_t>(bindFlags.size()),
			.pBindingFlags = bindFlags.data()
		};

		std::array<vk::DescriptorSetLayoutBinding, 2> bindings = { {
			{
				.binding = 0,
				.descriptorType = vk::DescriptorType::eCombinedImageSampler,
				//TODO: make descriptorCount configurable
				.descriptorCount = 2048,
				.stageFlags = vk::ShaderStageFlagBits::eFragment
			},
			// Dedicated single-image binding for the active skybox cubemap: a
			// samplerCube is not the same SPIR-V resource kind as the sampler2D
			// bindless array above (different VkImageViewType), so it cannot
			// alias binding 0 the way the shadow-atlas comparison sampler does.
			{
				.binding = 1,
				.descriptorType = vk::DescriptorType::eCombinedImageSampler,
				.descriptorCount = 1,
				.stageFlags = vk::ShaderStageFlagBits::eFragment
			},
		} };
		vk::DescriptorSetLayoutCreateInfo descriptorSetLayoutCreateInfo = {
			.pNext = &extendedInfo,
			.flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
			.bindingCount = static_cast<uint32_t>(bindings.size()),
			.pBindings = bindings.data(),
		};

		return descriptorSetLayoutCache.get(descriptorSetLayoutCreateInfo);
	}
	DescriptorSetLayouts::DescriptorSetLayouts(DescriptorSetLayoutCache& descriptorSetLayoutCache) :
		descriptorSetLayoutCache(descriptorSetLayoutCache),
		globalDescriptorSetLayout(CreateGlobalDescriptorSetLayout(descriptorSetLayoutCache)),
		textureDescriptorSetLayout(CreateTextureDescriptorSetLayout(descriptorSetLayoutCache)),
		storeDescriptorSetLayout(CreateStoreDescriptorSetLayout(descriptorSetLayoutCache)) {
	}
}