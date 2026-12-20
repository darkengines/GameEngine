#include "DecalsPanel.hpp"

#include <algorithm>
#include <imgui.h>

namespace drk::Editors::Panels {
	namespace {
		constexpr const char *decalsRootPath = "../../../assets/decals";
		constexpr float thumbnailSize = 64.0f;

		bool isImageFile(const std::filesystem::path &path) {
			auto extension = path.extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return extension == ".png" || extension == ".tga";
		}
	}  // namespace

	DecalsPanel::DecalsPanel(EditorState &editorState, TextureAssetCache &textureCache)
		: editorState(editorState), textureCache(textureCache) {}

	void DecalsPanel::scan() {
		decals.clear();
		std::error_code errorCode;
		if (!std::filesystem::is_directory(decalsRootPath, errorCode))
			return;
		for (const auto &entry : std::filesystem::directory_iterator(decalsRootPath, errorCode)) {
			if (entry.is_regular_file() && isImageFile(entry.path())) {
				decals.push_back({ std::string(), entry.path() });
			} else if (entry.is_directory()) {
				std::error_code innerError;
				for (const auto &inner : std::filesystem::directory_iterator(entry.path(), innerError))
					if (inner.is_regular_file() && isImageFile(inner.path()))
						decals.push_back({ entry.path().filename().string(), inner.path() });
			}
		}
		std::sort(decals.begin(), decals.end(), [](const auto &left, const auto &right) {
			if (left.collection != right.collection)
				return left.collection < right.collection;
			return left.path < right.path;
		});
	}

	void DecalsPanel::render() {
		if (ImGui::Begin("Decals")) {
			ImGui::TextDisabled("assets/decals/ - PNG with alpha");
			if (ImGui::Button("Rescan"))
				scanned = false;
			if (!scanned) {
				scan();
				scanned = true;
			}
			ImGui::SetNextItemWidth(140.0f);
			ImGui::DragFloat2("Size", &editorState.decalSize.x, 0.05f, 0.05f, 8.0f, "%.2f m");
			if (!editorState.decalTexturePath.empty() && editorState.tool == EditorTool::PlaceDecal)
				ImGui::TextWrapped("Click a surface in the viewport to stamp %s",
					std::filesystem::path(editorState.decalTexturePath).filename().string().c_str());
			ImGui::SetNextItemWidth(-1.0f);
			ImGui::InputTextWithHint("##decalFilter", "search...", filter, sizeof(filter));
			ImGui::Separator();

			const std::string needle = filter;
			const auto matches = [&](const std::string &haystack) {
				if (needle.empty())
					return true;
				const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
					[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
				return it != haystack.end();
			};
			constexpr int maxShown = 60;
			int shown = 0;
			int matching = 0;
			std::string lastCollection = "\x01";
			int column = 0;
			for (const auto &decal : decals) {
				if (!matches(decal.path.stem().string()) && !matches(decal.collection))
					continue;
				matching++;
				if (shown >= maxShown)
					continue;
				shown++;
				if (decal.collection != lastCollection) {
					lastCollection = decal.collection;
					if (column != 0)
						ImGui::NewLine();
					column = 0;
					ImGui::SeparatorText(decal.collection.empty() ? "(uncategorized)" : decal.collection.c_str());
				}
				const auto generic = decal.path.generic_string();
				const bool isArmed = editorState.decalTexturePath == generic;
				ImGui::PushID(generic.c_str());
				if (column != 0)
					ImGui::SameLine();
				const auto thumbnail = textureCache.getThumbnail(decal.path);
				bool clicked;
				if (isArmed)
					ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
				if (thumbnail)
					clicked = ImGui::ImageButton("##decal", thumbnail, ImVec2(thumbnailSize, thumbnailSize));
				else
					clicked = ImGui::Button(decal.path.stem().string().c_str(), ImVec2(thumbnailSize, thumbnailSize));
				if (isArmed)
					ImGui::PopStyleColor();
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", decal.path.filename().string().c_str());
				if (clicked) {
					editorState.decalTexturePath = generic;
					editorState.tool = EditorTool::PlaceDecal;
				}
				ImGui::PopID();
				column = (column + 1) % 4;
			}
			if (matching > shown) {
				ImGui::NewLine();
				ImGui::TextDisabled("(+%d more - refine the search)", matching - shown);
			}
			if (decals.empty())
				ImGui::TextDisabled("(none found - drop PNGs into assets/decals/)");
		}
		ImGui::End();
	}
}  // namespace drk::Editors::Panels
