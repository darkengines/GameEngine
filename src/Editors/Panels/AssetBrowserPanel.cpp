#include "AssetBrowserPanel.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>

#include "../../Assets/AssetExporter.hpp"
#include "../../Assets/NativeAssetFormat.hpp"

namespace drk::Editors::Panels {
	namespace {
		constexpr const char *assetsRootPath = "../../../assets";
		constexpr float thumbnailSize = 56.0f;

		bool isImageFile(const std::filesystem::path &path) {
			auto extension = path.extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".tga";
		}
	}  // namespace

	AssetBrowserPanel::AssetBrowserPanel(entt::registry &registry,
		const Loaders::AssimpLoader &assimpLoader,
		TextureAssetCache &textureCache,
		std::function<void()> onAssetsChanged,
		std::function<void(const std::string &)> onPlaceModel)
		: registry(registry),
		  assimpLoader(assimpLoader),
		  textureCache(textureCache),
		  onAssetsChanged(std::move(onAssetsChanged)),
		  onPlaceModel(std::move(onPlaceModel)),
		  importDialog(0, "d:") {
		importDialog.SetTitle("Import model (Assimp source -> native asset)");
		importDialog.SetTypeFilters({ ".fbx", ".glb", ".gltf", ".obj", ".dae", ".3ds" });
	}

	void AssetBrowserPanel::scan() {
		models.clear();
		looseTextures.clear();
		selectedModel = -1;
		std::error_code errorCode;
		if (!std::filesystem::is_directory(assetsRootPath, errorCode))
			return;
		for (const auto &entry : std::filesystem::directory_iterator(assetsRootPath, errorCode)) {
			if (entry.is_regular_file() && isImageFile(entry.path())) {
				looseTextures.push_back(entry.path());
				continue;
			}
			if (!entry.is_directory())
				continue;
			const auto name = entry.path().filename().string();
			// Special-purpose directories get their own panels.
			if (name == "materials" || name == "skyboxes" || name == "decals" || name == "textures")
				continue;
			const auto manifestPath = entry.path() / (name + Assets::NativeAssetManifestExtension);
			if (!std::filesystem::exists(manifestPath, errorCode))
				continue;

			ModelEntry model;
			model.name = name;
			model.directory = entry.path();
			const auto preview = entry.path() / "preview.png";
			if (std::filesystem::exists(preview, errorCode))
				model.previewPath = preview;
			try {
				nlohmann::json manifest;
				std::ifstream manifestFile(manifestPath);
				manifestFile >> manifest;
				const auto &entities = manifest.value("entities", nlohmann::json::array());
				model.entityCount = static_cast<int>(entities.size());
				for (const auto &entityJson : entities)
					for (const auto &componentJson : entityJson.value("components", nlohmann::json::array()))
						if (componentJson.value("type", std::string()) == "MeshResource")
							model.meshCount++;
				model.animationCount = static_cast<int>(manifest.value("animations", nlohmann::json::array()).size());
			} catch (const std::exception &) {
				// Unreadable manifest - still list the directory, without stats.
			}
			std::error_code textureError;
			const auto texturesDirectory = entry.path() / Assets::NativeAssetTexturesDirectory;
			if (std::filesystem::is_directory(texturesDirectory, textureError))
				for (const auto &textureEntry : std::filesystem::directory_iterator(texturesDirectory, textureError))
					if (textureEntry.is_regular_file() && isImageFile(textureEntry.path()))
						model.texturePaths.push_back(textureEntry.path());
			models.push_back(std::move(model));
		}
		std::sort(models.begin(), models.end(), [](const auto &left, const auto &right) { return left.name < right.name; });
	}

	void AssetBrowserPanel::importSource(const std::filesystem::path &sourcePath) {
		const auto outputDirectory = std::filesystem::path(assetsRootPath) / sourcePath.stem().string();
		try {
			Assets::AssetExporter::exportAsset(assimpLoader, sourcePath, outputDirectory);
			importStatus = "Imported " + sourcePath.filename().string() + " -> assets/" + sourcePath.stem().string();
			scanned = false;
			if (onAssetsChanged)
				onAssetsChanged();
		} catch (const std::exception &exception) {
			importStatus = std::string("Import failed: ") + exception.what();
		}
	}

	void AssetBrowserPanel::render() {
		if (ImGui::Begin("Assets")) {
			if (!scanned) {
				scan();
				scanned = true;
			}
			if (ImGui::Button("Import model..."))
				importDialog.Open();
			ImGui::SameLine();
			if (ImGui::Button("Rescan"))
				scanned = false;
			if (!importStatus.empty())
				ImGui::TextWrapped("%s", importStatus.c_str());
			ImGui::Separator();

			ImGui::TextDisabled("Native model assets (assets/<name>/) - click a tile for details");
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##modelFilter", "search...", filter, sizeof(filter));
			const std::string needle = filter;
			const auto matches = [&](const std::string &haystack) {
				if (needle.empty())
					return true;
				const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
					[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
				return it != haystack.end();
			};

			// Gallery grid: clay-render tiles wide enough to recognize a
			// model at a glance; column count follows the panel width.
			constexpr float tileSize = 132.0f;
			const float cellWidth = tileSize + ImGui::GetStyle().ItemSpacing.x;
			const int columns = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / cellWidth));
			constexpr int maxShown = 60;  // every shown tile is a live texture
			int shownModels = 0;
			int matchingModels = 0;
			int column = 0;
			for (int modelIndex = 0; modelIndex < static_cast<int>(models.size()); modelIndex++) {
				const auto &model = models[modelIndex];
				if (!matches(model.name))
					continue;
				matchingModels++;
				if (shownModels >= maxShown)
					continue;
				shownModels++;
				if (column != 0)
					ImGui::SameLine();
				ImGui::PushID(model.name.c_str());
				ImGui::BeginGroup();
				const auto preview =
					model.previewPath.empty() ? ImTextureID{} : textureCache.getThumbnail(model.previewPath);
				const bool isSelected = selectedModel == modelIndex;
				if (isSelected)
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				bool clicked;
				if (preview)
					clicked = ImGui::ImageButton("##model", preview, ImVec2(tileSize, tileSize));
				else
					clicked = ImGui::Button(model.name.c_str(), ImVec2(tileSize, tileSize));
				if (isSelected)
					ImGui::PopStyleColor();
				std::string caption = model.name;
				if (caption.size() > 17)
					caption = caption.substr(0, 16) + "~";
				ImGui::TextUnformatted(caption.c_str());
				ImGui::EndGroup();
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
					ImGui::SetTooltip("%s - click to place", model.name.c_str());
				if (clicked) {
					// Click = place into the scene (the expected gesture);
					// the tile also becomes the details selection below.
					selectedModel = modelIndex;
					if (onPlaceModel)
						onPlaceModel(model.directory.generic_string());
				}
				ImGui::PopID();
				column = (column + 1) % columns;
			}
			if (column != 0)
				ImGui::NewLine();
			if (matchingModels > shownModels)
				ImGui::TextDisabled("(+%d more - refine the search)", matchingModels - shownModels);
			if (models.empty())
				ImGui::TextDisabled("(none yet - use Import model...)");

			// Details of the selected model, under the gallery.
			if (selectedModel >= 0 && selectedModel < static_cast<int>(models.size())) {
				const auto &model = models[selectedModel];
				ImGui::SeparatorText(model.name.c_str());
				ImGui::Text("%d entities, %d meshes, %d animation clips", model.entityCount, model.meshCount,
					model.animationCount);
				ImGui::TextDisabled("place it from the Scenes panel");
				int shown = 0;
				for (const auto &texturePath : model.texturePaths) {
					const auto thumbnail = textureCache.getThumbnail(texturePath);
					if (thumbnail) {
						ImGui::Image(thumbnail, ImVec2(thumbnailSize, thumbnailSize));
						if (ImGui::IsItemHovered())
							ImGui::SetTooltip("%s", texturePath.filename().string().c_str());
						if (++shown % 5 != 0)
							ImGui::SameLine();
						if (shown >= 15) {
							ImGui::NewLine();
							ImGui::TextDisabled("(+%d more)", static_cast<int>(model.texturePaths.size()) - shown);
							break;
						}
					}
				}
				ImGui::NewLine();
			}

			if (!looseTextures.empty()) {
				ImGui::SeparatorText("Loose textures (assets/)");
				int shown = 0;
				for (const auto &texturePath : looseTextures) {
					const auto thumbnail = textureCache.getThumbnail(texturePath);
					if (thumbnail) {
						ImGui::Image(thumbnail, ImVec2(thumbnailSize, thumbnailSize));
						if (ImGui::IsItemHovered())
							ImGui::SetTooltip("%s", texturePath.filename().string().c_str());
						if (++shown % 5 != 0)
							ImGui::SameLine();
					}
				}
				ImGui::NewLine();
			}
		}
		ImGui::End();

		importDialog.Display();
		if (importDialog.HasSelected()) {
			importSource(importDialog.GetSelected());
			importDialog.ClearSelected();
		}
	}
}  // namespace drk::Editors::Panels
