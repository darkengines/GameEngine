#include "MaterialLibrary.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

#include "../Assets/ComponentCodec.hpp"
#include "../Assets/NativeAssetFormat.hpp"
#include "../Common/Components/Name.hpp"
#include "../Materials/Components/Material.hpp"

namespace drk::Editors {
	namespace {
		bool hasManifest(const std::filesystem::path &directory) {
			return std::filesystem::exists(directory / (directory.filename().string() + Assets::NativeAssetManifestExtension));
		}

		std::string sanitizeName(std::string name) {
			for (auto &c : name)
				if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_')
					c = '_';
			return name.empty() ? std::string("Material") : name;
		}
	}  // namespace

	MaterialLibrary::MaterialLibrary(entt::registry &registry, std::filesystem::path rootDirectory)
		: registry(registry), rootDirectory(std::move(rootDirectory)) {
		rescan();
	}

	void MaterialLibrary::rescan() {
		libraryEntries.clear();
		std::error_code errorCode;
		if (!std::filesystem::is_directory(rootDirectory, errorCode))
			return;
		const auto previewOf = [](const std::filesystem::path &directory) {
			auto preview = directory / "preview.png";
			std::error_code previewError;
			return std::filesystem::exists(preview, previewError) ? preview : std::filesystem::path();
		};
		for (const auto &entry : std::filesystem::directory_iterator(rootDirectory, errorCode)) {
			if (!entry.is_directory())
				continue;
			if (hasManifest(entry.path())) {
				libraryEntries.push_back(
					{ entry.path().filename().string(), std::string(), entry.path(), previewOf(entry.path()) });
				continue;
			}
			// One level of collection directories: assets/materials/<Collection>/<Name>/
			std::error_code innerError;
			for (const auto &inner : std::filesystem::directory_iterator(entry.path(), innerError)) {
				if (inner.is_directory() && hasManifest(inner.path()))
					libraryEntries.push_back({ inner.path().filename().string(), entry.path().filename().string(),
						inner.path(), previewOf(inner.path()) });
			}
		}
		std::sort(libraryEntries.begin(), libraryEntries.end(), [](const auto &left, const auto &right) {
			if (left.collection != right.collection)
				return left.collection < right.collection;
			return left.name < right.name;
		});
	}

	entt::entity MaterialLibrary::loadMaterial(const std::filesystem::path &directory) {
		const auto key = directory.generic_string();
		if (const auto found = materialsByDirectory.find(key); found != materialsByDirectory.end())
			return found->second;

		const auto manifestPath = directory / (directory.filename().string() + Assets::NativeAssetManifestExtension);
		nlohmann::json manifest;
		{
			std::ifstream manifestFile(manifestPath);
			if (!manifestFile.is_open()) {
				std::cerr << "MaterialLibrary: failed to open " << manifestPath << std::endl;
				return entt::null;
			}
			try {
				manifestFile >> manifest;
			} catch (const std::exception &exception) {
				std::cerr << "MaterialLibrary: bad manifest " << manifestPath << ": " << exception.what() << std::endl;
				return entt::null;
			}
		}

		// Same two-pass generic load AssetManager uses, minus the mesh blob
		// (material directories have no geometry).
		const auto &entitiesJson = manifest.at("entities");
		std::unordered_map<int, entt::entity> idToEntity;
		idToEntity.reserve(entitiesJson.size());
		for (const auto &entityJson : entitiesJson)
			idToEntity[entityJson.at("id").get<int>()] = registry.create();

		const std::vector<char> emptyBlob;
		Assets::ComponentLoadContext context{
			.registry = registry, .idToEntity = idToEntity, .meshBlob = emptyBlob, .assetDirectory = directory
		};
		const auto &codecRegistry = Assets::BuiltinCodecs::registry();
		for (const auto &entityJson : entitiesJson) {
			const auto target = idToEntity.at(entityJson.at("id").get<int>());
			for (const auto &componentJson : entityJson.value("components", nlohmann::json::array())) {
				const auto type = componentJson.value("type", std::string());
				const auto *codec = codecRegistry.find(type);
				if (!codec) {
					std::cerr << "MaterialLibrary: unknown component type \"" << type << "\" in " << manifestPath
							  << std::endl;
					continue;
				}
				codec->load(target, componentJson, context);
			}
		}

		entt::entity materialEntity = entt::null;
		for (const auto &[id, entity] : idToEntity)
			if (registry.all_of<Materials::Components::Material>(entity))
				materialEntity = entity;
		if (materialEntity == entt::null) {
			std::cerr << "MaterialLibrary: no Material entity in " << manifestPath << std::endl;
			return entt::null;
		}
		materialsByDirectory[key] = materialEntity;
		return materialEntity;
	}

	std::filesystem::path MaterialLibrary::saveMaterial(
		entt::entity materialEntity, const std::string &name, const std::string &collection) {
		const auto *material = registry.try_get<Materials::Components::Material>(materialEntity);
		if (!material)
			return {};

		const auto safeName = sanitizeName(name);
		auto directory = rootDirectory;
		if (!collection.empty())
			directory /= sanitizeName(collection);
		directory /= safeName;

		// Export set: the material's distinct texture entities first (so ids
		// referenced by the Material component exist), then the material.
		std::vector<entt::entity> exportOrder;
		const auto addTexture = [&](entt::entity textureEntity) {
			if (textureEntity == entt::null || !registry.valid(textureEntity))
				return;
			if (std::find(exportOrder.begin(), exportOrder.end(), textureEntity) == exportOrder.end())
				exportOrder.push_back(textureEntity);
		};
		addTexture(material->baseColorTexture);
		addTexture(material->ambientColorTexture);
		addTexture(material->diffuseColorTexture);
		addTexture(material->specularColorTexture);
		addTexture(material->normalMap);
		addTexture(material->metallicRoughnessTexture);
		addTexture(material->metallicTexture);
		addTexture(material->roughnessTexture);
		addTexture(material->ambientOcclusionTexture);
		addTexture(material->displacementTexture);
		exportOrder.push_back(materialEntity);

		std::unordered_map<entt::entity, int> idByEntity;
		for (const auto entity : exportOrder)
			idByEntity[entity] = static_cast<int>(idByEntity.size());

		std::error_code errorCode;
		std::filesystem::create_directories(directory, errorCode);

		std::vector<char> meshBlob;  // stays empty - no geometry in a material
		Assets::ComponentSaveContext saveContext{
			.registry = registry, .idByEntity = idByEntity, .meshBlob = meshBlob, .assetDirectory = directory
		};
		const auto &codecRegistry = Assets::BuiltinCodecs::registry();
		nlohmann::json entitiesJson = nlohmann::json::array();
		for (const auto entity : exportOrder) {
			nlohmann::json componentsJson = nlohmann::json::array();
			for (const auto &[type, codec] : codecRegistry.all()) {
				nlohmann::json componentJson;
				if (codec.save(entity, componentJson, saveContext)) {
					componentJson["type"] = type;
					componentsJson.push_back(std::move(componentJson));
				}
			}
			nlohmann::json entityJson;
			entityJson["id"] = idByEntity.at(entity);
			entityJson["components"] = std::move(componentsJson);
			entitiesJson.push_back(std::move(entityJson));
		}

		nlohmann::json manifest;
		manifest["version"] = Assets::NativeAssetFormatVersion;
		manifest["entities"] = std::move(entitiesJson);

		const auto manifestPath = directory / (safeName + Assets::NativeAssetManifestExtension);
		std::ofstream manifestFile(manifestPath);
		if (!manifestFile.is_open()) {
			std::cerr << "MaterialLibrary: failed to write " << manifestPath << std::endl;
			return {};
		}
		manifestFile << manifest.dump(1, '\t');
		manifestFile.close();

		// The just-saved directory is this material's canonical home now -
		// cache it so "apply" after "save" reuses the same entity.
		materialsByDirectory[directory.generic_string()] = materialEntity;
		rescan();
		return directory;
	}
}  // namespace drk::Editors
