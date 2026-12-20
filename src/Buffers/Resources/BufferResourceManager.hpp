#pragma once

#include <vector>
#include <vulkan/vulkan.hpp>

#include "../../Devices/Buffer.hpp"
#include "../../Devices/BufferUploadResult.hpp"
#include "../../Devices/Device.hpp"
#include "../../Devices/DeviceContext.hpp"

namespace drk::Buffers::Resources {
	class BufferResourceManager {
		protected:
			Devices::DeviceContext& deviceContext;
			std::vector<Devices::Buffer> buffers;

		public:
			BufferResourceManager(Devices::DeviceContext& deviceContext) : deviceContext(deviceContext) {}
			~BufferResourceManager() {
				for (const auto buffer : buffers) {
					deviceContext.DestroyBuffer(buffer);
				}
			}
			template <typename TElement>
			Devices::BufferUploadResult upload(std::vector<std::span<TElement>> sourceBuffer, vk::BufferUsageFlags memoryUsage, const std::string& name) {
				const auto& uploadResult = Devices::Device::uploadBuffers(
						deviceContext.PhysicalDevice, deviceContext.device, deviceContext.GraphicQueue, deviceContext.CommandPool, deviceContext.Allocator, sourceBuffer, memoryUsage,
						name.c_str()
					);

				buffers.push_back(uploadResult.buffer);

				return uploadResult;
			}

			// One entry per upload() batch (vertex and index buffers are
			// separate batches, and every mesh uploaded together in the same
			// batch shares one buffer) - a lower bound on distinct geometry
			// VkBuffers, not one-per-mesh.
			uint32_t getBufferCount() const { return static_cast<uint32_t>(buffers.size()); }
	};
}  // namespace drk::Buffers::Resources