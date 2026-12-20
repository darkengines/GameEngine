#include "GpuStatsSystem.hpp"

#include <algorithm>
#include <array>
#include <vk_mem_alloc.h>

#include "../../Nodes/Components/NodeMesh.hpp"

namespace drk::Graphics::Systems {
	GpuStatsSystem::GpuStatsSystem(
		const Devices::DeviceContext &deviceContext,
		Engine::EngineState &engineState,
		entt::registry &registry,
		Buffers::Resources::BufferResourceManager &bufferResourceManager
	) : deviceContext(deviceContext),
		engineState(engineState),
		registry(registry),
		bufferResourceManager(bufferResourceManager) {
		// Force-create NodeMesh's component pool now, on the main thread during
		// DI construction (before the render loop's Taskflow graph can run).
		// update() calls registry.storage<NodeMesh>() every frame; entt lazily
		// creates a type's pool on first touch, and doing that for the first
		// time from two threads at once (this call racing a Taskflow task that
		// also touches NodeMesh for the first time) is not safe.
		registry.storage<Nodes::Components::NodeMesh>();
	}

	void GpuStatsSystem::update(float deltaTime) {
		const float instantFps = deltaTime > 0.0001f ? 1.0f / deltaTime : 0.0f;
		smoothedFps = smoothedFps <= 0.0f ? instantFps : smoothedFps + (instantFps - smoothedFps) * 0.1f;
		stats.fps = smoothedFps;

		// vmaGetHeapBudgets is documented as fast enough to call every frame
		// (unlike vmaCalculateStatistics, which walks every allocation).
		std::array<VmaBudget, VK_MAX_MEMORY_HEAPS> budgets{};
		vmaGetHeapBudgets(deviceContext.Allocator, budgets.data());
		const auto memoryProperties = deviceContext.PhysicalDevice.getMemoryProperties();
		stats.vramUsedBytes = 0;
		stats.vramBudgetBytes = 0;
		for (uint32_t heapIndex = 0; heapIndex < memoryProperties.memoryHeapCount; heapIndex++) {
			if (memoryProperties.memoryHeaps[heapIndex].flags & vk::MemoryHeapFlagBits::eDeviceLocal) {
				stats.vramUsedBytes += budgets[heapIndex].usage;
				stats.vramBudgetBytes += budgets[heapIndex].budget;
			}
		}

		stats.vertexIndexBufferCount = bufferResourceManager.getBufferCount();
		stats.textureCount = engineState.textureStore->getTextureCount();

		uint32_t objectBufferCount = 0;
		uint32_t drawBufferCount = 0;
		for (auto &frameState : engineState.frameStates) {
			for (const auto &[typeIndex, store] : frameState.Stores)
				objectBufferCount += static_cast<uint32_t>(store->stores.size());
			for (const auto &[typeIndex, store] : frameState.UniformStores)
				drawBufferCount += static_cast<uint32_t>(store->stores.size());
		}
		stats.objectBufferCount = objectBufferCount;
		stats.drawBufferCount = drawBufferCount;

		stats.meshInstanceCount = static_cast<uint32_t>(registry.storage<Nodes::Components::NodeMesh>().size());
	}
}  // namespace drk::Graphics::Systems
