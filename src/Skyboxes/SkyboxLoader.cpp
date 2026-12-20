#include "SkyboxLoader.hpp"

#include <stb_image.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <glm/glm.hpp>
#include <glm/gtc/packing.hpp>
#include <stdexcept>
#include <vk_mem_alloc.h>

#include "../Devices/Device.hpp"

namespace drk::Skyboxes {
	namespace {
		struct FacePixels {
			int width;
			int height;
			std::vector<unsigned char> bytes;  // already in the destination format's binary layout
		};

		FacePixels loadFaceLdr(const std::string &path) {
			int width, height, channels;
			auto *pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
			if (!pixels)
				throw std::runtime_error("Failed to load skybox face: " + path);
			FacePixels face{ width, height, {} };
			face.bytes.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
			stbi_image_free(pixels);
			return face;
		}

		// Vulkan's buffer-to-image copy is a byte-for-byte transfer - the
		// staging data must already match the destination format's binary
		// layout, so stb's float32 output is packed to float16 on the CPU
		// before it ever reaches the GPU.
		FacePixels loadFaceHdr(const std::string &path) {
			int width, height, channels;
			auto *pixels = stbi_loadf(path.c_str(), &width, &height, &channels, 4);
			if (!pixels)
				throw std::runtime_error("Failed to load HDR skybox face: " + path);
			FacePixels face{ width, height, {} };
			const size_t texelComponentCount = static_cast<size_t>(width) * height * 4;
			face.bytes.resize(texelComponentCount * sizeof(uint16_t));
			auto *half = reinterpret_cast<uint16_t *>(face.bytes.data());
			for (size_t i = 0; i < texelComponentCount; i++)
				half[i] = glm::packHalf1x16(pixels[i]);
			stbi_image_free(pixels);
			return face;
		}

		// Device::transitionLayout hardcodes layerCount=1 (built for regular 2D
		// textures) and cannot express a 6-layer barrier; this mirrors its
		// access-mask/stage logic for the two transitions a cubemap upload
		// needs, with layerCount=6.
		void transitionCubemap(const vk::CommandBuffer &commandBuffer,
			vk::Image image,
			vk::ImageLayout oldLayout,
			vk::ImageLayout newLayout) {
			vk::ImageMemoryBarrier barrier{
				.oldLayout = oldLayout,
				.newLayout = newLayout,
				.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
				.image = image,
				.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6 },
			};
			vk::PipelineStageFlags source, destination;
			if (oldLayout == vk::ImageLayout::eUndefined && newLayout == vk::ImageLayout::eTransferDstOptimal) {
				barrier.srcAccessMask = {};
				barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
				source = vk::PipelineStageFlagBits::eTopOfPipe;
				destination = vk::PipelineStageFlagBits::eTransfer;
			} else {
				barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
				barrier.dstAccessMask = vk::AccessFlagBits::eShaderRead;
				source = vk::PipelineStageFlagBits::eTransfer;
				destination = vk::PipelineStageFlagBits::eFragmentShader;
			}
			commandBuffer.pipelineBarrier(source, destination, {}, {}, {}, { barrier });
		}

		// Shared upload path: one staging buffer holding all 6 faces
		// contiguously (in +X,-X,+Y,-Y,+Z,-Z order), copied into a single
		// VK_IMAGE_VIEW_TYPE_CUBE image.
		Devices::Texture uploadCubemapFaces(
			const Devices::DeviceContext &deviceContext, vk::Format format, uint32_t tileSize, const std::array<const std::vector<unsigned char> *, 6> &faces) {
			const vk::DeviceSize faceByteLength = static_cast<vk::DeviceSize>(faces[0]->size());

			VmaAllocationCreateInfo stagingAllocationCreateInfo{
				.flags = VmaAllocationCreateFlagBits::VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT,
				.usage = VmaMemoryUsage::VMA_MEMORY_USAGE_AUTO,
				.requiredFlags = (VkMemoryPropertyFlags)(vk::MemoryPropertyFlagBits::eHostVisible |
					vk::MemoryPropertyFlagBits::eHostCoherent),
			};
			const auto stagingBuffer = deviceContext.CreateBuffer(
				vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent,
				vk::BufferUsageFlagBits::eTransferSrc,
				stagingAllocationCreateInfo,
				faceByteLength * 6,
				"Skybox.StagingBuffer");

			unsigned char *stagingMemory;
			Devices::Device::mapBuffer(deviceContext.Allocator, stagingBuffer, (void **)&stagingMemory);
			for (uint32_t face = 0; face < 6; face++)
				memcpy(stagingMemory + face * faceByteLength, faces[face]->data(), faceByteLength);
			Devices::Device::unmapBuffer(deviceContext.Allocator, stagingBuffer);

			vk::ImageCreateInfo imageCreateInfo{
				.flags = vk::ImageCreateFlagBits::eCubeCompatible,
				.imageType = vk::ImageType::e2D,
				.format = format,
				.extent = { tileSize, tileSize, 1 },
				.mipLevels = 1,
				.arrayLayers = 6,
				.samples = vk::SampleCountFlagBits::e1,
				.usage = vk::ImageUsageFlagBits::eTransferDst | vk::ImageUsageFlagBits::eSampled,
			};
			const auto image = deviceContext.createImage(imageCreateInfo, vk::MemoryPropertyFlagBits::eDeviceLocal);

			auto commandBuffer = Devices::Device::beginSingleTimeCommands(deviceContext.device, deviceContext.CommandPool);
			transitionCubemap(commandBuffer, image.image, vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal);
			for (uint32_t face = 0; face < 6; face++) {
				vk::BufferImageCopy region{
					.bufferOffset = face * faceByteLength,
					.imageSubresource = { vk::ImageAspectFlagBits::eColor, 0, face, 1 },
					.imageExtent = { tileSize, tileSize, 1 },
				};
				commandBuffer.copyBufferToImage(
					stagingBuffer.buffer, image.image, vk::ImageLayout::eTransferDstOptimal, 1, &region);
			}
			transitionCubemap(
				commandBuffer, image.image, vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal);
			Devices::Device::endSingleTimeCommands(
				deviceContext.device, deviceContext.GraphicQueue, deviceContext.CommandPool, commandBuffer);
			deviceContext.DestroyBuffer(stagingBuffer);

			vk::ImageViewCreateInfo imageViewCreateInfo{
				.image = image.image,
				.viewType = vk::ImageViewType::eCube,
				.format = format,
				.subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 6 },
			};
			const auto imageView = deviceContext.device.createImageView(imageViewCreateInfo);

			return Devices::Texture{
				.image = image,
				.imageView = imageView,
				.imageCreateInfo = imageCreateInfo,
				.imageViewCreateInfo = imageViewCreateInfo,
				.memoryProperties = vk::MemoryPropertyFlagBits::eDeviceLocal,
			};
		}
	}  // namespace

	Devices::Texture SkyboxLoader::loadCubemap(
		const Devices::DeviceContext &deviceContext, const std::array<std::string, 6> &facePaths) {
		const bool isHdr = stbi_is_hdr(facePaths[0].c_str());

		std::vector<FacePixels> faces;
		faces.reserve(6);
		for (const auto &path : facePaths)
			faces.push_back(isHdr ? loadFaceHdr(path) : loadFaceLdr(path));

		const auto width = static_cast<uint32_t>(faces[0].width);
		const auto height = static_cast<uint32_t>(faces[0].height);
		for (const auto &face : faces)
			if (static_cast<uint32_t>(face.width) != width || static_cast<uint32_t>(face.height) != height)
				throw std::runtime_error("Skybox faces must all share the same dimensions.");

		const auto format = isHdr ? vk::Format::eR16G16B16A16Sfloat : vk::Format::eR8G8B8A8Srgb;
		std::array<const std::vector<unsigned char> *, 6> faceBytes;
		for (uint32_t face = 0; face < 6; face++)
			faceBytes[face] = &faces[face].bytes;
		return uploadCubemapFaces(deviceContext, format, width, faceBytes);
	}

	Devices::Texture SkyboxLoader::loadCubemapCross(const Devices::DeviceContext &deviceContext, const std::string &path) {
		int width, height, channels;
		auto *pixels = stbi_load(path.c_str(), &width, &height, &channels, 4);
		if (!pixels)
			throw std::runtime_error("Failed to load skybox cross: " + path);

		// Horizontal cross: 4 columns x 3 rows of square tiles, empty corners.
		//     . +Y . .
		//     -X +Z +X -Z
		//     . -Y . .
		// Tiles are used as-is (no per-tile rotation): the standard
		// convention skybox render/export tools already lay them out
		// face-local-UV-correct for direct cropping.
		if (width % 4 != 0 || height % 3 != 0 || width / 4 != height / 3) {
			stbi_image_free(pixels);
			throw std::runtime_error(
				"Skybox cross " + path + " must be a 4x3 grid of square tiles (width/4 == height/3).");
		}
		const auto tileSize = static_cast<uint32_t>(width / 4);
		const auto rowStride = static_cast<size_t>(width) * 4;
		const size_t tileByteLength = static_cast<size_t>(tileSize) * tileSize * 4;

		auto extractTile = [&](uint32_t tileCol, uint32_t tileRow) {
			std::vector<unsigned char> tile(tileByteLength);
			const size_t tileRowByteLength = static_cast<size_t>(tileSize) * 4;
			for (uint32_t row = 0; row < tileSize; row++) {
				const auto *srcRow = pixels + (static_cast<size_t>(tileRow) * tileSize + row) * rowStride +
					static_cast<size_t>(tileCol) * tileSize * 4;
				memcpy(tile.data() + static_cast<size_t>(row) * tileRowByteLength, srcRow, tileRowByteLength);
			}
			return tile;
		};

		// +X,-X,+Y,-Y,+Z,-Z order (Vulkan cube face order).
		const auto plusX = extractTile(2, 1);
		const auto minusX = extractTile(0, 1);
		const auto plusY = extractTile(1, 0);
		const auto minusY = extractTile(1, 2);
		const auto plusZ = extractTile(1, 1);
		const auto minusZ = extractTile(3, 1);
		stbi_image_free(pixels);

		const std::array<const std::vector<unsigned char> *, 6> faceBytes{
			&plusX, &minusX, &plusY, &minusY, &plusZ, &minusZ
		};
		return uploadCubemapFaces(deviceContext, vk::Format::eR8G8B8A8Srgb, tileSize, faceBytes);
	}

	Devices::Texture SkyboxLoader::loadEquirectangular(
		const Devices::DeviceContext &deviceContext, const std::string &path) {
		int width, height, channels;
		// stbi_loadf handles .hdr natively and promotes LDR panoramas to
		// float, so one path serves both; the output cubemap is float16
		// either way, preserving .hdr dynamic range.
		auto *pixels = stbi_loadf(path.c_str(), &width, &height, &channels, 4);
		if (!pixels)
			throw std::runtime_error("Failed to load equirectangular skybox: " + path);

		const uint32_t faceSize = std::min<uint32_t>(1024u, std::max<uint32_t>(64u, static_cast<uint32_t>(height / 2)));

		// Bilinear equirect lookup: wrap horizontally, clamp vertically.
		const auto sample = [&](float u, float v, float *outRgba) {
			u = u - std::floor(u);
			v = std::clamp(v, 0.0f, 1.0f);
			const float x = u * static_cast<float>(width) - 0.5f;
			const float y = v * static_cast<float>(height) - 0.5f;
			const int x0 = static_cast<int>(std::floor(x));
			const int y0 = static_cast<int>(std::floor(y));
			const float fx = x - static_cast<float>(x0);
			const float fy = y - static_cast<float>(y0);
			const auto texel = [&](int px, int py) {
				px = ((px % width) + width) % width;
				py = std::clamp(py, 0, height - 1);
				return pixels + (static_cast<size_t>(py) * width + px) * 4;
			};
			const float *t00 = texel(x0, y0);
			const float *t10 = texel(x0 + 1, y0);
			const float *t01 = texel(x0, y0 + 1);
			const float *t11 = texel(x0 + 1, y0 + 1);
			for (int component = 0; component < 4; component++)
				outRgba[component] = (t00[component] * (1.0f - fx) + t10[component] * fx) * (1.0f - fy) +
					(t01[component] * (1.0f - fx) + t11[component] * fx) * fy;
		};

		// Standard cube-face direction conventions (+X,-X,+Y,-Y,+Z,-Z; u
		// right, v down in face-local UV) - the same mapping the shadow/
		// skybox samplers assume.
		const auto faceDirection = [](uint32_t face, float uc, float vc) {
			switch (face) {
				case 0: return glm::vec3(1.0f, -vc, -uc);
				case 1: return glm::vec3(-1.0f, -vc, uc);
				case 2: return glm::vec3(uc, 1.0f, vc);
				case 3: return glm::vec3(uc, -1.0f, -vc);
				case 4: return glm::vec3(uc, -vc, 1.0f);
				default: return glm::vec3(-uc, -vc, -1.0f);
			}
		};

		constexpr float pi = 3.14159265358979323846f;
		const size_t faceComponentCount = static_cast<size_t>(faceSize) * faceSize * 4;
		std::array<std::vector<unsigned char>, 6> faces;
		for (uint32_t face = 0; face < 6; face++) {
			faces[face].resize(faceComponentCount * sizeof(uint16_t));
			auto *half = reinterpret_cast<uint16_t *>(faces[face].data());
			for (uint32_t y = 0; y < faceSize; y++) {
				const float vc = (static_cast<float>(y) + 0.5f) / static_cast<float>(faceSize) * 2.0f - 1.0f;
				for (uint32_t x = 0; x < faceSize; x++) {
					const float uc = (static_cast<float>(x) + 0.5f) / static_cast<float>(faceSize) * 2.0f - 1.0f;
					const auto direction = glm::normalize(faceDirection(face, uc, vc));
					const float longitude = std::atan2(direction.z, direction.x);
					const float latitude = std::acos(std::clamp(direction.y, -1.0f, 1.0f));
					float rgba[4];
					sample((longitude + pi) / (2.0f * pi), latitude / pi, rgba);
					auto *destination = half + (static_cast<size_t>(y) * faceSize + x) * 4;
					for (int component = 0; component < 4; component++)
						destination[component] = glm::packHalf1x16(rgba[component]);
				}
			}
		}
		stbi_image_free(pixels);

		const std::array<const std::vector<unsigned char> *, 6> faceBytes{
			&faces[0], &faces[1], &faces[2], &faces[3], &faces[4], &faces[5]
		};
		return uploadCubemapFaces(deviceContext, vk::Format::eR16G16B16A16Sfloat, faceSize, faceBytes);
	}
}  // namespace drk::Skyboxes
