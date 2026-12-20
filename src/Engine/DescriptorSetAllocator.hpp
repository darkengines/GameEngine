#pragma once
#include <vulkan/vulkan.hpp>
#include <mutex>
#include <optional>
#include <vector>
#include "../Devices/DeviceContext.hpp"

namespace drk::Engine {

	class DescriptorSetAllocator {
		public:
			explicit DescriptorSetAllocator(const Devices::DeviceContext& deviceContext);
			DescriptorSetAllocator(DescriptorSetAllocator&& descriptorSetAllocator) noexcept;
			~DescriptorSetAllocator();

			std::vector<vk::DescriptorSet>
			allocateDescriptorSets(const std::vector<vk::DescriptorSetLayout>& descriptorSetLayouts);

		protected:
			vk::DescriptorPool getCurrentPool();
			const Devices::DeviceContext& deviceContext;
			std::vector<vk::DescriptorPool> pools;
			std::optional<vk::DescriptorPool> currentPool;
			// Callers reach this from Taskflow worker threads (e.g.
			// SceneSystem::updateDraws/updateShadowDraws run with no
			// ordering edge between them, so both can lazily first-touch a
			// new FrameState::getUniformStore<T>() - and therefore this
			// allocator - on the same frame). vkAllocateDescriptorSets/pool
			// creation is otherwise unsynchronized and races on
			// currentPool/pools; this mutex serializes the whole (rare -
			// only grows on first-touch-per-type or pool exhaustion)
			// operation. Not copied/moved: the move constructor below
			// default-constructs a fresh one, correct because the move only
			// ever happens during single-threaded setup.
			std::mutex allocationMutex;
	};
}