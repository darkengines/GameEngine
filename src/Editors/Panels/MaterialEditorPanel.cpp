#include "MaterialEditorPanel.hpp"

#include <algorithm>
#include <imgui.h>

#include "../../Common/Components/Name.hpp"
#include "../../Materials/Components/Material.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Nodes/Components/NodeMesh.hpp"
#include "../Components/InstanceOwnedMaterial.hpp"
#include "../MaterialTools.hpp"

namespace drk::Editors::Panels {
	namespace {
		constexpr const char *assetsRootPath = "../../../assets";
		constexpr float thumbnailSize = 48.0f;

		bool isImageFile(const std::filesystem::path &path) {
			auto extension = path.extension().string();
			std::transform(extension.begin(), extension.end(), extension.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			return extension == ".png" || extension == ".jpg" || extension == ".jpeg" || extension == ".tga";
		}
	}  // namespace

	MaterialEditorPanel::MaterialEditorPanel(entt::registry &registry,
		Engine::EngineState &engineState,
		EditorState &editorState,
		TextureAssetCache &textureCache,
		MaterialLibrary &materialLibrary)
		: registry(registry),
		  engineState(engineState),
		  editorState(editorState),
		  textureCache(textureCache),
		  materialLibrary(materialLibrary) {}

	void MaterialEditorPanel::scanTextureFiles() {
		textureFiles.clear();
		std::error_code errorCode;
		if (!std::filesystem::is_directory(assetsRootPath, errorCode))
			return;
		for (auto iterator = std::filesystem::recursive_directory_iterator(assetsRootPath, errorCode);
			iterator != std::filesystem::end(iterator); iterator.increment(errorCode)) {
			if (errorCode)
				break;
			if (iterator->is_regular_file() && isImageFile(iterator->path()))
				textureFiles.push_back(iterator->path());
		}
		std::sort(textureFiles.begin(), textureFiles.end());
	}

	std::vector<entt::entity> MaterialEditorPanel::collectParts(entt::entity rootEntity) {
		// Stable depth-first order shared with scene serialization, so "part
		// N" here is the same part a saved scene's material override targets.
		return MaterialTools::collectMeshParts(registry, rootEntity);
	}

	bool MaterialEditorPanel::textureSlot(const char *label,
		entt::entity &slotEntity,
		Textures::TextureType slotType,
		entt::entity materialEntity) {
		bool changed = false;
		ImGui::PushID(label);
		const auto thumbnail = textureCache.getEntityThumbnail(slotEntity);
		const bool openPicker = thumbnail
			? ImGui::ImageButton("##slot", thumbnail, ImVec2(thumbnailSize, thumbnailSize))
			: ImGui::Button(slotEntity == entt::null ? "none" : "...", ImVec2(thumbnailSize, thumbnailSize));
		ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::TextUnformatted(label);
		if (slotEntity != entt::null && registry.valid(slotEntity)) {
			if (const auto *name = registry.try_get<Common::Components::Name>(slotEntity))
				ImGui::TextDisabled("%s", name->name.c_str());
			if (ImGui::SmallButton("Clear")) {
				slotEntity = entt::null;
				changed = true;
			}
		} else {
			ImGui::TextDisabled("(no texture)");
		}
		ImGui::EndGroup();

		if (openPicker)
			ImGui::OpenPopup("texturePicker");
		if (ImGui::BeginPopup("texturePicker")) {
			if (!textureFilesScanned) {
				scanTextureFiles();
				textureFilesScanned = true;
			}
			ImGui::SetNextItemWidth(220.0f);
			ImGui::InputTextWithHint("##filter", "filter...", textureFilter, sizeof(textureFilter));
			ImGui::SameLine();
			if (ImGui::SmallButton("Rescan"))
				scanTextureFiles();
			ImGui::Separator();
			if (ImGui::BeginChild("##textureList", ImVec2(360.0f, 320.0f))) {
				const std::string filter = textureFilter;
				int shown = 0;
				for (const auto &path : textureFiles) {
					const auto generic = path.generic_string();
					if (!filter.empty() && generic.find(filter) == std::string::npos)
						continue;
					ImGui::PushID(generic.c_str());
					const auto fileThumbnail = textureCache.getThumbnail(path);
					bool clicked;
					if (fileThumbnail)
						clicked = ImGui::ImageButton("##pick", fileThumbnail, ImVec2(thumbnailSize, thumbnailSize));
					else
						clicked = ImGui::Button("...", ImVec2(thumbnailSize, thumbnailSize));
					ImGui::SameLine();
					// Path relative to assets/ reads better than the ../.. prefix.
					auto display = generic;
					if (const auto rootPosition = display.find("assets/"); rootPosition != std::string::npos)
						display = display.substr(rootPosition + 7);
					if (ImGui::Selectable(display.c_str(), false, 0, ImVec2(0.0f, thumbnailSize)))
						clicked = true;
					if (clicked) {
						const auto textureEntity = textureCache.getTextureEntity(path, slotType);
						if (textureEntity != entt::null) {
							slotEntity = textureEntity;
							changed = true;
							ImGui::CloseCurrentPopup();
						}
					}
					ImGui::PopID();
					if (++shown >= 200)
						break;  // keep the popup responsive on huge trees
				}
			}
			ImGui::EndChild();
			ImGui::EndPopup();
		}
		ImGui::PopID();
		return changed;
	}

	void MaterialEditorPanel::render(entt::entity selectedEntity) {
		if (!ImGui::Begin("Material")) {
			ImGui::End();
			return;
		}

		// Part list: the selected root's mesh parts; keep the edited part in
		// step with the selection.
		auto parts = collectParts(selectedEntity);
		if (editorState.editedNodeMeshEntity != entt::null &&
			(!registry.valid(editorState.editedNodeMeshEntity) ||
				(std::find(parts.begin(), parts.end(), editorState.editedNodeMeshEntity) == parts.end() && !parts.empty())))
			editorState.editedNodeMeshEntity = entt::null;
		if (editorState.editedNodeMeshEntity == entt::null && !parts.empty())
			editorState.editedNodeMeshEntity = parts.front();

		if (parts.empty()) {
			ImGui::TextUnformatted("Select an object with a mesh.");
		} else if (parts.size() > 1) {
			ImGui::Text("%d mesh parts:", static_cast<int>(parts.size()));
			int partIndex = 0;
			for (const auto part : parts) {
				const auto &nodeMesh = registry.get<Nodes::Components::NodeMesh>(part);
				const auto *meshName = registry.try_get<Common::Components::Name>(nodeMesh.meshEntity);
				const auto label = meshName ? meshName->name : std::to_string(partIndex);
				ImGui::PushID(static_cast<int>(part));
				if (ImGui::Selectable(label.c_str(), part == editorState.editedNodeMeshEntity))
					editorState.editedNodeMeshEntity = part;
				ImGui::PopID();
				partIndex++;
			}
			ImGui::Separator();
		}

		const auto partEntity = editorState.editedNodeMeshEntity;
		const auto materialEntity = MaterialTools::effectiveMaterial(registry, partEntity);
		if (materialEntity != entt::null) {
			auto &material = registry.get<Materials::Components::Material>(materialEntity);

			if (const auto *name = registry.try_get<Common::Components::Name>(materialEntity))
				ImGui::Text("Material: %s", name->name.c_str());
			else
				ImGui::Text("Material: #%d", static_cast<int>(materialEntity));

			const bool isOwned = registry.all_of<Components::InstanceOwnedMaterial>(materialEntity);
			if (isOwned) {
				ImGui::TextDisabled("unique to this object (unsaved)");
			} else {
				ImGui::TextDisabled("shared - edits affect every user");
				ImGui::SameLine();
				if (ImGui::SmallButton("Make unique"))
					MaterialTools::ensureUniqueMaterial(registry, engineState, partEntity);
			}
			if (MaterialTools::hasOverride(registry, partEntity)) {
				ImGui::SameLine();
				if (ImGui::SmallButton("Reset to mesh material"))
					MaterialTools::clearMaterialOverride(registry, engineState, partEntity);
			}
			ImGui::Separator();

			// Re-read: the buttons above may have swapped the effective material.
			const auto editedEntity = MaterialTools::effectiveMaterial(registry, partEntity);
			if (editedEntity != entt::null && registry.valid(editedEntity)) {
				auto &edited = registry.get<Materials::Components::Material>(editedEntity);
				bool changed = false;

				changed |= textureSlot("Albedo", edited.diffuseColorTexture, Textures::TextureType::DiffuseColor, editedEntity);
				changed |= textureSlot("Normal", edited.normalMap, Textures::TextureType::NormalMap, editedEntity);
				changed |= textureSlot("Metalness", edited.metallicTexture, Textures::TextureType::MetalnessMap, editedEntity);
				changed |= textureSlot("Roughness", edited.roughnessTexture, Textures::TextureType::RoughnessMap, editedEntity);
				changed |= textureSlot(
					"Occlusion", edited.ambientOcclusionTexture, Textures::TextureType::AmbientOcclusionMap, editedEntity);
				changed |= textureSlot(
					"Height", edited.displacementTexture, Textures::TextureType::DisplacementMap, editedEntity);
				if (edited.displacementTexture != entt::null) {
					ImGui::SetNextItemWidth(140.0f);
					changed |= ImGui::DragFloat("Parallax depth", &edited.displacementScale, 0.005f, 0.0f, 0.3f, "%.3f");
				}

				ImGui::Separator();
				changed |= ImGui::ColorEdit4("Diffuse", &edited.diffuseColor.x);
				changed |= ImGui::ColorEdit4("Specular", &edited.specularColor.x);
				changed |= ImGui::Checkbox("Transparent", &edited.hasTransparency);

				ImGui::SeparatorText("UV transform");
				changed |= ImGui::DragFloat2("Offset", &edited.uvOffset.x, 0.01f);
				changed |= ImGui::DragFloat2("Tiling", &edited.uvScale.x, 0.01f, 0.01f, 64.0f);
				float rotationDegrees = glm::degrees(edited.uvRotation);
				if (ImGui::DragFloat("Rotation", &rotationDegrees, 1.0f, -360.0f, 360.0f, "%.0f deg")) {
					edited.uvRotation = glm::radians(rotationDegrees);
					changed = true;
				}
				const char *wrapModes[] = { "repeat", "no-repeat", "mirror" };
				changed |= ImGui::Combo("Wrap", &edited.uvWrap, wrapModes, 3);

				ImGui::SeparatorText("Procedural");
				const char *patterns[] = { "none", "world checker", "object checker", "spherical checker" };
				changed |= ImGui::Combo("Pattern", &edited.proceduralPattern, patterns, 4);
				changed |= ImGui::DragFloat("Pattern scale", &edited.patternScale, 0.05f, 0.01f, 16.0f);

				if (changed) {
					MaterialTools::markMaterialChanged(registry, engineState, editedEntity);
					MaterialTools::resyncDraw(registry, engineState, partEntity);
				}
			}
		}

		ImGui::SeparatorText("Library");
		if (ImGui::SmallButton("Rescan library")) {
			materialLibrary.rescan();
			textureFilesScanned = false;
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%d materials", static_cast<int>(materialLibrary.entries().size()));
		ImGui::SetNextItemWidth(-1.0f);
		ImGui::InputTextWithHint("##libraryFilter", "search (name or collection)...", libraryFilter, sizeof(libraryFilter));
		const auto matchesFilter = [](const std::string &haystack, const std::string &needle) {
			if (needle.empty())
				return true;
			const auto it = std::search(haystack.begin(), haystack.end(), needle.begin(), needle.end(),
				[](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)b); });
			return it != haystack.end();
		};
		const std::string needle = libraryFilter;
		// Gallery grid: lit-sphere previews sized for at-a-glance browsing,
		// as many columns as the (deliberately wide) panel affords.
		constexpr float tileSize = 108.0f;
		const float cellWidth = tileSize + ImGui::GetStyle().ItemSpacing.x;
		const int columns = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / cellWidth));
		std::string lastCollection = "\x01";  // never matches a real tag
		int shownEntries = 0;
		int matchingEntries = 0;
		int column = 0;
		constexpr int maxShownEntries = 80;  // every shown tile is a live texture
		for (const auto &entry : materialLibrary.entries()) {
			if (!matchesFilter(entry.name, needle) && !matchesFilter(entry.collection, needle))
				continue;
			matchingEntries++;
			if (shownEntries >= maxShownEntries)
				continue;
			if (entry.collection != lastCollection) {
				lastCollection = entry.collection;
				if (column != 0)
					ImGui::NewLine();
				column = 0;
				ImGui::SeparatorText(entry.collection.empty() ? "(uncategorized)" : entry.collection.c_str());
			}
			if (column != 0)
				ImGui::SameLine();
			ImGui::PushID(entry.directory.generic_string().c_str());
			ImGui::BeginGroup();
			const auto preview = entry.previewPath.empty() ? ImTextureID{} : textureCache.getThumbnail(entry.previewPath);
			bool clicked;
			if (preview)
				clicked = ImGui::ImageButton("##preview", preview, ImVec2(tileSize, tileSize));
			else
				clicked = ImGui::Button(entry.name.c_str(), ImVec2(tileSize, tileSize));
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s%s%s", entry.collection.c_str(), entry.collection.empty() ? "" : " / ",
					entry.name.c_str());
			// Truncated caption under the tile keeps rows compact.
			std::string caption = entry.name;
			if (caption.size() > 14)
				caption = caption.substr(0, 13) + "~";
			ImGui::TextUnformatted(caption.c_str());
			ImGui::EndGroup();
			if (clicked && partEntity != entt::null) {
				const auto libraryMaterial = materialLibrary.loadMaterial(entry.directory);
				if (libraryMaterial != entt::null)
					MaterialTools::setMaterialOverride(registry, engineState, partEntity, libraryMaterial);
			}
			ImGui::PopID();
			shownEntries++;
			column = (column + 1) % columns;
		}
		if (column != 0)
			ImGui::NewLine();
		if (matchingEntries > shownEntries)
			ImGui::TextDisabled("(+%d more - refine the search)", matchingEntries - shownEntries);

		ImGui::SeparatorText("Save current material");
		ImGui::SetNextItemWidth(160.0f);
		ImGui::InputTextWithHint("##saveName", "name", saveName, sizeof(saveName));
		ImGui::SetNextItemWidth(160.0f);
		ImGui::InputTextWithHint("##saveCollection", "collection (optional)", saveCollection, sizeof(saveCollection));
		const auto currentMaterial = MaterialTools::effectiveMaterial(registry, partEntity);
		if (ImGui::Button("Save to library") && currentMaterial != entt::null && saveName[0] != '\0') {
			const auto savedDirectory = materialLibrary.saveMaterial(currentMaterial, saveName, saveCollection);
			if (!savedDirectory.empty()) {
				// The saved material is a library material now - name it after
				// its directory and drop the instance-owned tag so it is no
				// longer destroyed with the object.
				registry.emplace_or_replace<Common::Components::Name>(currentMaterial, std::string(saveName));
				registry.remove<Components::InstanceOwnedMaterial>(currentMaterial);
			}
		}

		ImGui::End();
	}
}  // namespace drk::Editors::Panels
