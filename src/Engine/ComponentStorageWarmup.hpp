#pragma once

#include <entt/entt.hpp>

#include "../Animations/Components/Animation.hpp"
#include "../Animations/Components/Bone.hpp"
#include "../Animations/Components/BoneInstanceWeightBufferView.hpp"
#include "../Animations/Components/NodeAnimation.hpp"
#include "../Animations/Components/RootBoneInstanceReference.hpp"
#include "../Animations/Components/Skinned.hpp"
#include "../Animations/Components/SkinnedBufferView.hpp"
#include "../Animations/Components/SkinnedMeshInstance.hpp"
#include "../Animations/Components/SkinnedVertexRangeBufferView.hpp"
#include "../Animations/Models/BoneMesh.hpp"
#include "../Animations/Models/BoneSpatial.hpp"
#include "../Assets/Components/Extremity.hpp"
#include "../Assets/Components/ExtremityCollection.hpp"
#include "../Assets/Components/ModelInstance.hpp"
#include "../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../BoundingVolumes/Components/Draw.hpp"
#include "../BoundingVolumes/Components/HasDraw.hpp"
#include "../BoundingVolumes/Models/AxisAlignedBoundingBox.hpp"
#include "../Cameras/Components/Camera.hpp"
#include "../Cameras/Components/CameraRefrence.hpp"
#include "../Cameras/Models/Camera.hpp"
#include "../Common/Components/Dirty.hpp"
#include "../Common/Components/Name.hpp"
#include "../Editors/Components/Decal.hpp"
#include "../Editors/Components/Handle.hpp"
#include "../Editors/Components/InstanceOwnedMaterial.hpp"
#include "../Engine/Models/Global.hpp"
#include "../Frustums/Components/Draw.hpp"
#include "../Frustums/Components/Frustum.hpp"
#include "../Frustums/Components/HasDraw.hpp"
#include "../Graphics/SynchronizationState.hpp"
#include "../Game/Components/PrefabInstance.hpp"
#include "../Lights/Components/DirectionalLight.hpp"
#include "../Lights/Components/Light.hpp"
#include "../Lights/Components/LightGizmo.hpp"
#include "../Lights/Components/LightPerspective.hpp"
#include "../Lights/Components/LightPerspectiveCollection.hpp"
#include "../Lights/Components/PointLight.hpp"
#include "../Lights/Components/Spotlight.hpp"
#include "../Lights/Components/SpotlightTarget.hpp"
#include "../Lights/Models/DirectionalLight.hpp"
#include "../Lights/Models/Light.hpp"
#include "../Lights/Models/LightPerspective.hpp"
#include "../Lights/Models/Spotlight.hpp"
#include "../Lines/Components/Line.hpp"
#include "../Lines/Models/LineDraw.hpp"
#include "../Materials/Components/Material.hpp"
#include "../Materials/Components/MaterialReference.hpp"
#include "../Materials/Models/Material.hpp"
#include "../Meshes/Components/HasShadowDraw.hpp"
#include "../Meshes/Components/Mesh.hpp"
#include "../Meshes/Components/MeshBufferView.hpp"
#include "../Meshes/Components/MeshDraw.hpp"
#include "../Meshes/Components/MeshResource.hpp"
#include "../Meshes/Components/ShadowMeshDraw.hpp"
#include "../Meshes/Models/Mesh.hpp"
#include "../Nodes/Components/Node.hpp"
#include "../Nodes/Components/NodeMesh.hpp"
#include "../Nodes/Components/NodeMeshCollection.hpp"
#include "../Nodes/Models/Node.hpp"
#include "../Physics/Components/Body.hpp"
#include "../Points/Models/PointDraw.hpp"
#include "../Scenes/Draws/SceneDraw.hpp"
#include "../Scenes/Draws/ShadowSceneDraw.hpp"
#include "../Spatials/Components/Spatial.hpp"
#include "../Spatials/Models/RelativeSpatial.hpp"
#include "../Spatials/Models/Spatial.hpp"
#include "../Stores/StoreItem.hpp"

namespace drk::Engine {
	// Mitigates a pre-existing, previously ~1/10-launches-reproducible race:
	// entt lazily creates a component type's storage pool on first touch
	// (registry.storage<T>()/assure<T>()), and that lazy creation mutates
	// the registry's internal type-pool vector - NOT thread-safe if two
	// Taskflow tasks with no ordering edge between them each first-touch a
	// (possibly different) component type in the same frame. Root::run()'s
	// taskflow has many such unordered-parallel siblings after the
	// sequential "Store allocation" task (spatial propagation, animation
	// update, per-type skinned-mesh-instance creation, per-light-type
	// processing, the updateStore per-storage-system subflow...), so this
	// was always possible in principle; placing a freshly-imported skinned
	// model (Mixamo import, this session) made it deterministically
	// reproducible by first-touching Animations::Components::SkinnedBufferView/
	// SkinnedMeshInstance/BoneInstanceWeightBufferView exactly when other
	// parallel siblings are also first-touching their own types.
	//
	// Fix: single-threaded warm-up, called once per frame from within the
	// already-sequential "Store allocation" task (see Root::run()) - BEFORE
	// any parallel sibling task can run this frame. registry.storage<T>()
	// creates the pool if absent and is a no-op otherwise, so this is cheap
	// (~microseconds) every frame once every pool already exists.
	//
	// Scope: every component/model-store type actually referenced by a
	// registry.view/get/try_get/any_of/all_of/emplace call in a system that
	// participates in the taskflow's parallel region (Animation/Spatial/
	// Camera/Light*/Mesh*/Scene systems), plus every StorageSystem<TModel,
	// TComponents...>'s own template arguments (those are exactly what
	// store()/updateStore() touch, and updateStore's own per-system subflow
	// is itself another parallel region). This is NOT a general solution to
	// "entt registries aren't thread-safe across type-erased pool creation"
	// - a newly added component type touched by a new parallel task still
	// needs adding here (or a more systemic fix, e.g. a single global
	// registry-pool mutex, later) - but it closes every path this session's
	// testing found or could construct from the current codebase.
	inline void warmUpComponentStorages(entt::registry &registry) {
		registry.storage<Animations::Components::Animation>();
		registry.storage<Animations::Components::Bone>();
		registry.storage<Animations::Components::BoneInstanceWeightBufferView>();
		registry.storage<Animations::Components::NodeAnimation>();
		registry.storage<Animations::Components::RootBoneInstanceReference>();
		registry.storage<Animations::Components::Skinned>();
		registry.storage<Animations::Components::SkinnedBufferView>();
		registry.storage<Animations::Components::SkinnedMeshInstance>();
		registry.storage<Animations::Components::SkinnedVertexRangeBufferView>();
		registry.storage<Assets::Components::ModelInstance>();
		registry.storage<Cameras::Components::Camera>();
		registry.storage<Common::Components::Name>();
		registry.storage<Editors::Components::Decal>();
		registry.storage<Editors::Components::Handle>();
		registry.storage<Editors::Components::InstanceOwnedMaterial>();
		registry.storage<Frustums::Components::Frustum>();
		registry.storage<Game::Components::PrefabInstance>();
		registry.storage<Lights::Components::DirectionalLight>();
		registry.storage<Lights::Components::Light>();
		registry.storage<Lights::Components::LightPerspective>();
		registry.storage<Lights::Components::LightPerspectiveCollection>();
		registry.storage<Lights::Components::PointLight>();
		registry.storage<Lights::Components::Spotlight>();
		registry.storage<Lights::Components::SpotlightTarget>();
		registry.storage<Materials::Components::Material>();
		registry.storage<Materials::Components::MaterialReference>();
		registry.storage<Meshes::Components::Mesh>();
		registry.storage<Meshes::Components::MeshBufferView>();
		registry.storage<Meshes::Components::MeshResource>();
		registry.storage<Nodes::Components::Node>();
		registry.storage<Nodes::Components::NodeMesh>();
		registry.storage<Nodes::Components::NodeMeshCollection>();
		registry.storage<Spatials::Components::Spatial<Animations::Components::Bone>>();
		registry.storage<Spatials::Components::Spatial<Spatials::Components::Absolute>>();
		registry.storage<Spatials::Components::Spatial<Spatials::Components::Relative>>();
		registry.storage<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Absolute>>>();
		registry.storage<Common::Components::Dirty<Spatials::Components::Spatial<Spatials::Components::Relative>>>();
		registry.storage<Common::Components::Dirty<Spatials::Components::Spatial<Animations::Components::Bone>>>();
		registry.storage<Stores::StoreItem<Cameras::Models::Camera>>();
		registry.storage<Stores::StoreItem<Lights::Models::Light>>();
		registry.storage<Stores::StoreItem<Lights::Models::LightPerspective>>();
		registry.storage<Stores::StoreItem<Materials::Models::Material>>();
		registry.storage<Stores::StoreItem<Meshes::Models::Mesh>>();
		registry.storage<Stores::StoreItem<Nodes::Models::Node>>();
		registry.storage<Stores::StoreItem<Spatials::Models::Spatial>>();

		// Types touched by gameplay code running next to the parallel region
		// (skeletal IK, physics bodies). A game adds its OWN component types
		// through GameApplication::onWarmUpStorages() - this header must not
		// know about any particular game.
		registry.storage<Assets::Components::Extremity>();
		registry.storage<Assets::Components::ExtremityCollection>();
		registry.storage<Physics::Components::Body>();

		// Every distinct Graphics::SynchronizationState<T> instantiated
		// anywhere in the engine (grepped src-wide) - each is itself a
		// first-touch-racy component type in its own right, emplaced by a
		// different system than the one that created the pool it decorates,
		// so it is not reliably covered by the pairings above.
		registry.storage<Graphics::SynchronizationState<BoundingVolumes::Models::AxisAlignedBoundingBox>>();
		registry.storage<Graphics::SynchronizationState<Animations::Models::BoneSpatial>>();
		registry.storage<Graphics::SynchronizationState<Cameras::Models::Camera>>();
		registry.storage<Graphics::SynchronizationState<Engine::Models::Global>>();
		registry.storage<Graphics::SynchronizationState<Lights::Models::DirectionalLight>>();
		registry.storage<Graphics::SynchronizationState<Lights::Models::Light>>();
		registry.storage<Graphics::SynchronizationState<Lights::Models::LightPerspective>>();
		registry.storage<Graphics::SynchronizationState<Lights::Models::Spotlight>>();
		registry.storage<Graphics::SynchronizationState<Materials::Models::Material>>();
		registry.storage<Graphics::SynchronizationState<Scenes::Draws::SceneDraw>>();
		registry.storage<Graphics::SynchronizationState<Scenes::Draws::ShadowSceneDraw>>();
		registry.storage<Graphics::SynchronizationState<Spatials::Models::RelativeSpatial>>();
		registry.storage<Graphics::SynchronizationState<Spatials::Models::Spatial>>();

		// Draw bookkeeping, first-touched by the "Emit draws" task (every
		// IDrawSystem::emitDraws) and the draw-update tasks on the first
		// frame something is visible - in parallel with tasks that only
		// succeed "Store allocation" ("Create skinned mesh instance", the
		// light passes...). An unwarmed type here made a pool creation race
		// those tasks' registry.get<T>() lookups: an intermittent (~3% of
		// launches) access violation in
		// AnimationSystem::createSkinnedMeshInstanceResources at startup.
		registry.storage<BoundingVolumes::Components::AxisAlignedBoundingBox>();
		registry.storage<BoundingVolumes::Components::Draw>();
		registry.storage<BoundingVolumes::Components::HasDraw>();
		registry.storage<Cameras::Components::CameraReference>();
		registry.storage<Frustums::Components::Draw>();
		registry.storage<Frustums::Components::HasDraw>();
		registry.storage<Lights::Components::LightGizmo>();
		registry.storage<Lines::Components::Line>();
		registry.storage<Lines::Models::LineDraw>();
		registry.storage<Meshes::Components::HasShadowDraw>();
		registry.storage<Meshes::Components::MeshDraw>();
		registry.storage<Meshes::Components::ShadowMeshDraw>();
		registry.storage<Points::Models::PointDraw>();
		registry.storage<Scenes::Draws::SceneDraw>();
		registry.storage<Scenes::Draws::ShadowSceneDraw>();
		registry.storage<Stores::StoreItem<Animations::Models::BoneMesh>>();
		registry.storage<Stores::StoreItem<Animations::Models::BoneSpatial>>();
		registry.storage<Stores::StoreItem<BoundingVolumes::Models::AxisAlignedBoundingBox>>();
	}
}  // namespace drk::Engine
