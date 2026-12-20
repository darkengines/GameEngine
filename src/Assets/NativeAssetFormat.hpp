#pragma once

namespace drk::Assets {
	// On-disk packaged-asset format v2: a directory tree per asset,
	// mirroring the ECS directly instead of a bespoke meshes[]/materials[]/
	// textures[]/skeleton[] schema - see ComponentCodec.hpp/BuiltinCodecs.cpp
	// for how entities/components are (de)serialized.
	//
	//   assets/<name>/<name>.json               - manifest: entities[] (each
	//                                              {id, components[]}) plus
	//                                              an animations[] path list
	//   assets/<name>/models/<name>.drkmesh.bin  - vertex/index blob, offsets
	//                                              referenced from
	//                                              MeshResource components
	//   assets/<name>/textures/*.png             - one real, viewable PNG per
	//                                              texture, referenced by
	//                                              relative path from Texture
	//                                              components
	//   assets/<name>/animations/*.json          - one file per clip, named,
	//                                              with a description
	//
	// All paths inside the manifest are relative to the manifest's own
	// directory. AssetExporter writes this tree (editor/import time, drives
	// Assimp + an ImportConfig sidecar); AssetManager reads it (drkgame/drk
	// runtime, never touches Assimp).
	inline constexpr int NativeAssetFormatVersion = 2;
	inline constexpr const char *NativeAssetManifestExtension = ".json";
	inline constexpr const char *NativeAssetMeshBinExtension = ".drkmesh.bin";
	inline constexpr const char *NativeAssetModelsDirectory = "models";
	inline constexpr const char *NativeAssetTexturesDirectory = "textures";
	inline constexpr const char *NativeAssetAnimationsDirectory = "animations";
}  // namespace drk::Assets
