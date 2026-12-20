#include "MaterialTools.hpp"

#include <functional>

#include "../Common/Components/Name.hpp"
#include "../Common/Components/ReferenceCount.hpp"
#include "../Graphics/SynchronizationState.hpp"
#include "../Materials/Components/Material.hpp"
#include "../Materials/Components/MaterialReference.hpp"
#include "../Materials/Models/Material.hpp"
#include "../Nodes/Components/Node.hpp"
#include "../Nodes/Components/NodeMesh.hpp"
#include "../Nodes/Components/NodeMeshCollection.hpp"
#include "../Scenes/Draws/SceneDraw.hpp"
#include "Components/InstanceOwnedMaterial.hpp"

namespace drk::Editors {

	void MaterialTools::install(entt::registry &registry) {
		// Coexists with PrefabFactory's and AssetManager's own hooks on the
		// same signal - each only acts on entities in its own domain (here:
		// override references pointing at InstanceOwnedMaterial entities).
		registry.on_destroy<Nodes::Components::NodeMesh>().connect<&MaterialTools::onNodeMeshDestroyed>();
	}

	void MaterialTools::onNodeMeshDestroyed(entt::registry &registry, entt::entity nodeMeshEntity) {
		const auto *overrideReference = registry.try_get<Materials::Components::MaterialReference>(nodeMeshEntity);
		if (!overrideReference || overrideReference->materialEntity == entt::null)
			return;
		if (!registry.valid(overrideReference->materialEntity))
			return;
		if (registry.all_of<Components::InstanceOwnedMaterial>(overrideReference->materialEntity))
			registry.destroy(overrideReference->materialEntity);
	}

	entt::entity MaterialTools::effectiveMaterial(entt::registry &registry, entt::entity nodeMeshEntity) {
		if (nodeMeshEntity == entt::null || !registry.valid(nodeMeshEntity))
			return entt::null;
		if (const auto *overrideReference = registry.try_get<Materials::Components::MaterialReference>(nodeMeshEntity))
			return overrideReference->materialEntity;
		const auto *nodeMesh = registry.try_get<Nodes::Components::NodeMesh>(nodeMeshEntity);
		if (!nodeMesh)
			return entt::null;
		if (const auto *meshReference = registry.try_get<Materials::Components::MaterialReference>(nodeMesh->meshEntity))
			return meshReference->materialEntity;
		return entt::null;
	}

	bool MaterialTools::hasOverride(entt::registry &registry, entt::entity nodeMeshEntity) {
		return nodeMeshEntity != entt::null && registry.valid(nodeMeshEntity) &&
			registry.all_of<Materials::Components::MaterialReference>(nodeMeshEntity);
	}

	entt::entity MaterialTools::ensureUniqueMaterial(
		entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity) {
		const auto current = effectiveMaterial(registry, nodeMeshEntity);
		if (current == entt::null)
			return entt::null;
		if (hasOverride(registry, nodeMeshEntity) && registry.all_of<Components::InstanceOwnedMaterial>(current))
			return current;  // already unique to this instance

		auto materialEntity = registry.create();
		// Texture entities are shared with the source - only the Material
		// component (colors, texture references, UV transform) is cloned.
		registry.emplace<Materials::Components::Material>(
			materialEntity, registry.get<Materials::Components::Material>(current));
		const auto *sourceName = registry.try_get<Common::Components::Name>(current);
		registry.emplace<Common::Components::Name>(
			materialEntity, (sourceName ? sourceName->name : std::string("Material")) + " (unique)");
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Components::InstanceOwnedMaterial>(materialEntity);

		setMaterialOverride(registry, engineState, nodeMeshEntity, materialEntity);
		return materialEntity;
	}

	void MaterialTools::setMaterialOverride(entt::registry &registry,
		Engine::EngineState &engineState,
		entt::entity nodeMeshEntity,
		entt::entity materialEntity) {
		if (nodeMeshEntity == entt::null || materialEntity == entt::null)
			return;
		if (const auto *previous = registry.try_get<Materials::Components::MaterialReference>(nodeMeshEntity)) {
			const auto previousMaterial = previous->materialEntity;
			if (previousMaterial != materialEntity && previousMaterial != entt::null && registry.valid(previousMaterial) &&
				registry.all_of<Components::InstanceOwnedMaterial>(previousMaterial))
				registry.destroy(previousMaterial);
		}
		registry.emplace_or_replace<Materials::Components::MaterialReference>(nodeMeshEntity, materialEntity);
		resyncDraw(registry, engineState, nodeMeshEntity);
	}

	void MaterialTools::clearMaterialOverride(
		entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity) {
		if (!hasOverride(registry, nodeMeshEntity))
			return;
		const auto overrideMaterial =
			registry.get<Materials::Components::MaterialReference>(nodeMeshEntity).materialEntity;
		registry.remove<Materials::Components::MaterialReference>(nodeMeshEntity);
		if (overrideMaterial != entt::null && registry.valid(overrideMaterial) &&
			registry.all_of<Components::InstanceOwnedMaterial>(overrideMaterial))
			registry.destroy(overrideMaterial);
		resyncDraw(registry, engineState, nodeMeshEntity);
	}

	void MaterialTools::markMaterialChanged(
		entt::registry &registry, Engine::EngineState &engineState, entt::entity materialEntity) {
		if (materialEntity == entt::null || !registry.valid(materialEntity))
			return;
		registry.emplace_or_replace<Graphics::SynchronizationState<Materials::Models::Material>>(
			materialEntity, engineState.getFrameCount());
	}

	void MaterialTools::resyncDraw(
		entt::registry &registry, Engine::EngineState &engineState, entt::entity nodeMeshEntity) {
		if (nodeMeshEntity == entt::null || !registry.valid(nodeMeshEntity))
			return;
		// The draw's transparency class participates in draw sorting - keep
		// it in step with the effective material.
		if (auto *sceneDraw = registry.try_get<Scenes::Draws::SceneDraw>(nodeMeshEntity)) {
			const auto materialEntity = effectiveMaterial(registry, nodeMeshEntity);
			if (materialEntity != entt::null)
				sceneDraw->hasTransparency = registry.get<Materials::Components::Material>(materialEntity).hasTransparency;
		}
		if (registry.all_of<Scenes::Draws::SceneDraw>(nodeMeshEntity))
			registry.emplace_or_replace<Graphics::SynchronizationState<Scenes::Draws::SceneDraw>>(
				nodeMeshEntity, engineState.getFrameCount());
	}

	std::vector<entt::entity> MaterialTools::collectMeshParts(entt::registry &registry, entt::entity rootEntity) {
		std::vector<entt::entity> parts;
		if (rootEntity == entt::null || !registry.valid(rootEntity))
			return parts;
		const std::function<void(entt::entity)> visit = [&](entt::entity entity) {
			if (const auto *collection = registry.try_get<Nodes::Components::NodeMeshCollection>(entity))
				for (const auto nodeMeshEntity : collection->nodeMeshes)
					parts.push_back(nodeMeshEntity);
			if (const auto *node = registry.try_get<Nodes::Components::Node>(entity))
				for (const auto child : node->children)
					visit(child);
		};
		visit(rootEntity);
		return parts;
	}
}  // namespace drk::Editors
