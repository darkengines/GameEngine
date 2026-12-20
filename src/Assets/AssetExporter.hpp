#pragma once

#include <filesystem>

#include "../Loaders/AssimpLoader.hpp"
#include "ImportConfig.hpp"

namespace drk::Assets {
	// Editor/import-time only: drives Assimp once to parse sourcePath, then
	// serializes the resulting entities/components generically (see
	// ComponentCodec.hpp/BuiltinCodecs.cpp) into a directory tree at
	// outputDirectory (see NativeAssetFormat.hpp). Never called by drkgame -
	// see AssetManager, which reads what this writes without touching
	// Assimp. importConfig, if given, supplies the gameplay intent
	// (Extremity/AttachmentPoint/TentacleSet) a source model has no concept
	// of - see ImportConfig.hpp.
	class AssetExporter {
		public:
			static void exportAsset(const Loaders::AssimpLoader &assimpLoader,
				const std::filesystem::path &sourcePath,
				const std::filesystem::path &outputDirectory,
				const ImportConfig *importConfig = nullptr);
	};
}  // namespace drk::Assets
