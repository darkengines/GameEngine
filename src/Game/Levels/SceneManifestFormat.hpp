#pragma once

namespace drk::Game::Levels {
	// Directory-tree format for a whole authored scene:
	// scenes/<name>/<name>.json - {"version":N,"entities":[{"id":N,"components":
	// [{"type":"PrefabPlacement"|"ModelReference",...}]}]}. Reuses the exact
	// manifest shape drk::Assets' native asset format uses (see
	// Assets/NativeAssetFormat.hpp) - a scene has no mesh/texture data of its
	// own (models are referenced by path into assets/*), so there is no
	// models/, textures/, or animations/ subdirectory here, unlike an asset
	// directory. Deliberately a second, additive format alongside
	// LevelSerializer's flat levels/*.json - see SceneSerializer.hpp.
	inline constexpr int NativeSceneFormatVersion = 1;
	inline constexpr const char *NativeSceneManifestExtension = ".json";
}  // namespace drk::Game::Levels
