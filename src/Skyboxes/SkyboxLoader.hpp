#pragma once

#include <array>
#include <string>

#include "../Devices/DeviceContext.hpp"
#include "../Devices/Texture.hpp"

namespace drk::Skyboxes {
	// Loads a 6-face cubemap from disk (+X,-X,+Y,-Y,+Z,-Z order - Vulkan's
	// cube face convention) and uploads it as a single VK_IMAGE_VIEW_TYPE_CUBE
	// texture. Faces are detected as HDR by extension/content (stb_image's
	// .hdr Radiance decoder) and stored as a 16-bit float cubemap; anything
	// else is loaded as regular 8-bit sRGB. All 6 faces must share the same
	// format and dimensions.
	class SkyboxLoader {
		public:
			static Devices::Texture loadCubemap(
				const Devices::DeviceContext &deviceContext, const std::array<std::string, 6> &facePaths);

			// Loads a single "horizontal cross" layout image (4x3 grid of
			// square tiles - empty corners, +Y above the middle row, -Y
			// below it, -X/+Z/+X/-Z left to right across it) and slices it
			// into the same 6-face cubemap loadCubemap() builds. This is the
			// common single-file distribution format for skybox art (the
			// tiles are already face-local-UV-correct with no per-tile
			// rotation needed - the standard convention render/export tools
			// use). LDR only (no stb_image .hdr path for a single-file
			// cross).
			static Devices::Texture loadCubemapCross(const Devices::DeviceContext &deviceContext, const std::string &path);

			// Loads a single equirectangular panorama (the standard HDRI
			// distribution format - e.g. ambientCG/PolyHaven .hdr files, but
			// any LDR panorama works too) and resamples it into the 6-face
			// cubemap the skybox pipeline consumes. Always produces a 16-bit
			// float cubemap (stbi_loadf promotes LDR sources), so .hdr keeps
			// its dynamic range. Face size = min(height/2, 1024).
			static Devices::Texture loadEquirectangular(const Devices::DeviceContext &deviceContext, const std::string &path);
	};
}  // namespace drk::Skyboxes
