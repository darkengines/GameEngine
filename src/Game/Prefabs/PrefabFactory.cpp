#include "PrefabFactory.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "../../Applications/Helpers.hpp"
#include "../../BoundingVolumes/Components/AxisAlignedBoundingBox.hpp"
#include "../../Common/Components/Name.hpp"
#include "../../Common/Components/ReferenceCount.hpp"
#include "../../Graphics/SynchronizationState.hpp"
#include "../../Lights/Components/Light.hpp"
#include "../../Lights/Models/Light.hpp"
#include "../../Lights/Systems/PointLightSystem.hpp"
#include "../../Materials/Components/Material.hpp"
#include "../../Materials/Components/MaterialReference.hpp"
#include "../../Meshes/Components/Mesh.hpp"
#include "../../Meshes/Components/MeshResource.hpp"
#include "../../Nodes/Components/Node.hpp"
#include "../../Nodes/Components/NodeMesh.hpp"
#include "../../Nodes/Components/NodeMeshCollection.hpp"
#include "../../Physics/Components/Body.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../Components/ParkedLight.hpp"
#include "../Components/PrefabInstance.hpp"
#include "../Components/PrefabKeys.hpp"

namespace drk::Game::Prefabs {
	namespace {
		std::array<int, 4> colorKey(glm::vec4 color) {
			return { static_cast<int>(color.r * 255.0f),
				static_cast<int>(color.g * 255.0f),
				static_cast<int>(color.b * 255.0f),
				static_cast<int>(color.a * 255.0f) };
		}

		Meshes::Components::MeshResource buildCubeMesh(glm::vec4 color) {
			Meshes::Components::MeshResource mesh;
			struct Face {
				glm::vec3 normal, tangent, bitangent;
			};
			const std::array<Face, 6> faces{ {
				{ { 0, 0, 1 }, { 1, 0, 0 }, { 0, 1, 0 } },    // front
				{ { 0, 0, -1 }, { -1, 0, 0 }, { 0, 1, 0 } },  // back
				{ { -1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },   // left
				{ { 1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },   // right
				{ { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } },   // top
				{ { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },   // bottom
			} };
			for (const auto &face : faces) {
				const auto base = static_cast<Meshes::VertexIndex>(mesh.vertices.size());
				const std::array<glm::vec2, 4> corners{
					{ { -0.5f, -0.5f }, { 0.5f, -0.5f }, { 0.5f, 0.5f }, { -0.5f, 0.5f } }
				};
				for (const auto &corner : corners) {
					Meshes::Vertex vertex{};
					const auto position = face.normal * 0.5f + face.tangent * corner.x + face.bitangent * corner.y;
					vertex.position = glm::vec4(position, 1.0f);
					vertex.normal = glm::vec4(face.normal, 0.0f);
					vertex.tangent = glm::vec4(face.tangent, 0.0f);
					vertex.bitangent = glm::vec4(face.bitangent, 0.0f);
					vertex.diffuseColor = color;
					vertex.textureCoordinates = glm::vec4(corner.x + 0.5f, corner.y + 0.5f, 0.0f, 0.0f);
					mesh.vertices.push_back(vertex);
				}
				mesh.indices.insert(mesh.indices.end(),
					{ base,
						static_cast<Meshes::VertexIndex>(base + 1),
						static_cast<Meshes::VertexIndex>(base + 2),
						static_cast<Meshes::VertexIndex>(base + 2),
						static_cast<Meshes::VertexIndex>(base + 3),
						base });
			}
			return mesh;
		}
	}  // namespace

	PrefabFactory::PrefabFactory(entt::registry &registry) : registry(registry) {
		// One connection covers every prefab/enemy visual using this factory's
		// meshes: fires whenever a NodeMesh instance (placed prefab, enemy
		// part...) is destroyed, releasing its reference on the shared mesh.
		registry.on_destroy<Nodes::Components::NodeMesh>().connect<&PrefabFactory::releaseMeshReference>(*this);
		registerBuiltinPrefabs();
	}

	void PrefabFactory::registerBuiltinPrefabs() {
		// Solid box: visual + static collider, both sized from the definition.
		auto solidBox = [](glm::vec4 color) {
			return [color](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) -> entt::entity {
				auto rootEntity = factory.createBoxVisual(definition.position, definition.rotation, definition.size, color);
				if (withColliders)
					factory.addStaticBoxBody(rootEntity, definition.size);
				return rootEntity;
			};
		};
		// Marker: small fixed-size visual, no collider - invisible in game
		// mode because LevelSerializer never instantiates these there.
		auto marker = [](glm::vec4 color) {
			return [color](PrefabFactory &factory, const PrefabDef &definition, bool /*withColliders*/) -> entt::entity {
				return factory.createBoxVisual(definition.position, definition.rotation, glm::vec3(0.5f), color);
			};
		};

		prefabRegistry.registerPrefab({
			.key = PrefabKeys::Floor,
			.displayName = "Floor",
			.defaultSize = { 8.0f, 0.5f, 8.0f },
			.construct = solidBox({ 0.35f, 0.35f, 0.4f, 1.0f }),
			.paletteVariants = { { "Ramp (tilted floor)", { 4.0f, 0.4f, 8.0f }, 25.0f } },
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::Wall,
			.displayName = "Wall",
			.defaultSize = { 8.0f, 4.0f, 0.5f },
			.construct = solidBox({ 0.55f, 0.5f, 0.45f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::Pillar,
			.displayName = "Pillar",
			.defaultSize = { 1.5f, 4.0f, 1.5f },
			.construct = solidBox({ 0.8f, 0.45f, 0.15f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = "Stairs",
			.displayName = "Stairs",
			.defaultSize = { 3.0f, 2.5f, 5.0f },
			.construct = [](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) {
				return factory.instantiateStairs(definition, withColliders);
			},
		});
		prefabRegistry.registerPrefab({
			.key = "Arch",
			.displayName = "Arch",
			.defaultSize = { 5.0f, 4.0f, 1.5f },
			.construct = [](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) {
				return factory.instantiateArch(definition, withColliders);
			},
		});
		prefabRegistry.registerPrefab({
			.key = "Corridor",
			.displayName = "Corridor",
			.defaultSize = { 4.0f, 3.5f, 10.0f },
			.construct = [](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) {
				return factory.instantiateCorridor(definition, withColliders);
			},
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::PlayerSpawn,
			.displayName = "Player spawn",
			.defaultSize = { 0.5f, 0.5f, 0.5f },
			.construct = marker({ 0.1f, 0.9f, 0.3f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::EnemySpawner,
			.displayName = "Enemy spawner",
			.defaultSize = { 0.5f, 0.5f, 0.5f },
			.construct = marker({ 0.9f, 0.15f, 0.15f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::HealthPickup,
			.displayName = "Health pickup",
			.defaultSize = { 0.35f, 0.35f, 0.35f },
			.construct =
				[](PrefabFactory &factory, const PrefabDef &definition, bool /*withColliders*/) -> entt::entity {
				return factory.createSphereVisual(definition.position, glm::vec3(0.35f), { 0.15f, 0.85f, 0.85f, 1.0f });
			},
		});
		prefabRegistry.registerPrefab({
			.key = PrefabKeys::PointLight,
			.displayName = "Point light",
			.defaultSize = { 0.3f, 0.3f, 0.3f },
			.construct = [](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) {
				return factory.instantiatePointLight(definition, withColliders);
			},
		});
		// Raw primitives (Primitives panel): neutral-toned building blocks
		// meant to receive a real material from the Material panel - same
		// solid-box recipe as Floor/Wall, just without a role-specific color
		// or size. "Plane" is a thin box, not an actual 2-sided plane, so it
		// keeps the collider/serialization behavior of every other solid.
		prefabRegistry.registerPrefab({
			.key = "Box",
			.displayName = "Box",
			.defaultSize = { 1.0f, 1.0f, 1.0f },
			.construct = solidBox({ 0.6f, 0.6f, 0.6f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = "Plane",
			.displayName = "Plane",
			.defaultSize = { 2.0f, 0.05f, 2.0f },
			.construct = solidBox({ 0.6f, 0.6f, 0.6f, 1.0f }),
		});
		prefabRegistry.registerPrefab({
			.key = "Sphere",
			.displayName = "Sphere",
			.defaultSize = { 1.0f, 1.0f, 1.0f },
			.construct =
				[](PrefabFactory &factory, const PrefabDef &definition, bool withColliders) -> entt::entity {
				auto rootEntity =
					factory.createSphereVisual(definition.position, definition.size, { 0.6f, 0.6f, 0.6f, 1.0f });
				if (withColliders)
					factory.addStaticBoxBody(rootEntity, definition.size);
				return rootEntity;
			},
		});
	}

	entt::entity PrefabFactory::getCubeMesh(glm::vec4 color) {
		const auto key = colorKey(color);
		auto cached = cubeMeshCache.find(key);
		if (cached != cubeMeshCache.end()) {
			registry.get<Common::Components::ReferenceCount>(cached->second).count++;
			return cached->second;
		}

		auto meshEntity = registry.create();
		registry.emplace<Common::Components::Name>(meshEntity, std::string("PrefabCube"));
		registry.emplace<Meshes::Components::MeshResource>(meshEntity, buildCubeMesh(color));
		registry.emplace<Common::Components::ReferenceCount>(meshEntity);

		auto materialEntity = registry.create();
		Materials::Components::Material material{
			.baseColor = color,
			.ambientColor = color * 0.4f,
			.diffuseColor = color,
			.specularColor = glm::vec4(0.2f, 0.2f, 0.2f, 1.0f),
			// World-space checker: 1m cells, aligned across all level boxes.
			.proceduralPattern = 1,
			.patternScale = 1.0f,
			.hasTransparency = false,
		};
		registry.emplace<Materials::Components::Material>(materialEntity, material);
		registry.emplace<Common::Components::Name>(materialEntity, std::string("PrefabCubeMaterial"));
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Materials::Components::MaterialReference>(meshEntity, materialEntity);

		cubeMeshCache[key] = meshEntity;
		return meshEntity;
	}

	entt::entity PrefabFactory::getSphereMesh(glm::vec4 color) {
		const auto key = colorKey(color);
		auto cached = sphereMeshCache.find(key);
		if (cached != sphereMeshCache.end()) {
			registry.get<Common::Components::ReferenceCount>(cached->second).count++;
			return cached->second;
		}

		auto mesh = drk::generateIcosphere(2);
		for (auto &vertex : mesh.vertices)
			vertex.diffuseColor = color;

		auto meshEntity = registry.create();
		registry.emplace<Common::Components::Name>(meshEntity, std::string("PrefabSphere"));
		registry.emplace<Meshes::Components::MeshResource>(meshEntity, std::move(mesh));
		registry.emplace<Common::Components::ReferenceCount>(meshEntity);

		auto materialEntity = registry.create();
		Materials::Components::Material material{
			.baseColor = color,
			.ambientColor = color * 0.4f,
			.diffuseColor = color,
			.specularColor = glm::vec4(0.3f, 0.3f, 0.3f, 1.0f),
			// Spherical lat/long checker: beach-ball cells, spins with the sphere.
			.proceduralPattern = 3,
			.patternScale = 0.5f,
			.hasTransparency = false,
		};
		registry.emplace<Materials::Components::Material>(materialEntity, material);
		registry.emplace<Common::Components::Name>(materialEntity, std::string("PrefabSphereMaterial"));
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Materials::Components::MaterialReference>(meshEntity, materialEntity);

		sphereMeshCache[key] = meshEntity;
		return meshEntity;
	}

	entt::entity PrefabFactory::createNode(entt::entity meshEntity, glm::vec3 position, glm::quat rotation, glm::vec3 size) {
		auto nodeEntity = registry.create();
		registry.emplace<Nodes::Components::Node>(nodeEntity, Nodes::Components::Node{});

		auto nodeMeshEntity = registry.create();
		registry.emplace<Nodes::Components::NodeMesh>(nodeMeshEntity,
			Nodes::Components::NodeMesh{ .nodeEntity = nodeEntity, .meshEntity = meshEntity });
		registry.emplace<Meshes::Components::Mesh>(nodeMeshEntity, false, false);
		registry.emplace<BoundingVolumes::Components::AxisAlignedBoundingBox>(nodeMeshEntity,
			BoundingVolumes::Components::AxisAlignedBoundingBox::fromMinMax(
				{ -0.5f, -0.5f, -0.5f, 1.0f }, { 0.5f, 0.5f, 0.5f, 1.0f }));

		Nodes::Components::NodeMeshCollection collection;
		collection.nodeMeshes.push_back(nodeMeshEntity);
		registry.emplace<Nodes::Components::NodeMeshCollection>(nodeEntity, std::move(collection));

		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Relative>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(size, 0.0f) });
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(nodeEntity,
			Spatials::Components::Spatial<Spatials::Components::Absolute>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(size, 0.0f) });
		return nodeEntity;
	}

	void PrefabFactory::addStaticBoxBody(entt::entity entity, glm::vec3 size) {
		Physics::Components::Body body{
			.motionType = JPH::EMotionType::Static, .mass = 0.0f, .collisionLayer = Physics::Layers::NON_MOVING
		};
		JPH::BoxShapeSettings shapeSettings(JPH::Vec3(size.x * 0.5f, size.y * 0.5f, size.z * 0.5f));
		shapeSettings.SetEmbedded();
		body.shape = shapeSettings.Create().Get();
		registry.emplace<Physics::Components::Body>(entity, body);
	}

	entt::entity PrefabFactory::createBoxVisual(glm::vec3 position, glm::quat rotation, glm::vec3 size, glm::vec4 color) {
		return createNode(getCubeMesh(color), position, rotation, size);
	}

	entt::entity PrefabFactory::createSphereVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color) {
		return createNode(getSphereMesh(color), position, glm::identity<glm::quat>(), size);
	}

	PrefabFactory::UniqueVisual PrefabFactory::createUniqueBoxVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color) {
		auto meshEntity = registry.create();
		registry.emplace<Common::Components::Name>(meshEntity, std::string("EnemyCube"));
		registry.emplace<Meshes::Components::MeshResource>(meshEntity, buildCubeMesh(color));
		// Never cached (each call gets a dedicated instance so hit-flash
		// mutation stays local), but still refcounted at 1: destroying the
		// owning NodeMesh releases it through the same generic path.
		registry.emplace<Common::Components::ReferenceCount>(meshEntity);
		auto materialEntity = registry.create();
		Materials::Components::Material material{
			.baseColor = color,
			.ambientColor = color * 0.4f,
			.diffuseColor = color,
			.specularColor = glm::vec4(0.2f, 0.2f, 0.2f, 1.0f),
			.proceduralPattern = 2,
			.patternScale = 0.45f,
			.hasTransparency = false,
		};
		registry.emplace<Materials::Components::Material>(materialEntity, material);
		registry.emplace<Common::Components::Name>(materialEntity, std::string("EnemyCubeMaterial"));
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Materials::Components::MaterialReference>(meshEntity, materialEntity);
		return { createNode(meshEntity, position, glm::identity<glm::quat>(), size), materialEntity };
	}

	PrefabFactory::UniqueVisual PrefabFactory::createUniqueSphereVisual(glm::vec3 position, glm::vec3 size, glm::vec4 color) {
		auto mesh = drk::generateIcosphere(2);
		for (auto &vertex : mesh.vertices)
			vertex.diffuseColor = color;
		auto meshEntity = registry.create();
		registry.emplace<Common::Components::Name>(meshEntity, std::string("EnemySphere"));
		registry.emplace<Meshes::Components::MeshResource>(meshEntity, std::move(mesh));
		registry.emplace<Common::Components::ReferenceCount>(meshEntity);
		auto materialEntity = registry.create();
		Materials::Components::Material material{
			.baseColor = color,
			.ambientColor = color * 0.4f,
			.diffuseColor = color,
			.specularColor = glm::vec4(0.3f, 0.3f, 0.3f, 1.0f),
			.proceduralPattern = 3,
			.patternScale = 0.6f,
			.hasTransparency = false,
		};
		registry.emplace<Materials::Components::Material>(materialEntity, material);
		registry.emplace<Common::Components::Name>(materialEntity, std::string("EnemySphereMaterial"));
		registry.emplace<Common::Components::ReferenceCount>(materialEntity);
		registry.emplace<Materials::Components::MaterialReference>(meshEntity, materialEntity);
		return { createNode(meshEntity, position, glm::identity<glm::quat>(), size), materialEntity };
	}

	entt::entity PrefabFactory::createGroupRoot(glm::vec3 position, glm::quat rotation) {
		auto rootEntity = registry.create();
		registry.emplace<Nodes::Components::Node>(rootEntity, Nodes::Components::Node{});
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(rootEntity,
			Spatials::Components::Spatial<Spatials::Components::Relative>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f) });
		registry.emplace<Spatials::Components::Spatial<Spatials::Components::Absolute>>(rootEntity,
			Spatials::Components::Spatial<Spatials::Components::Absolute>{
				.position = glm::vec4(position, 1.0f), .rotation = rotation, .scale = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f) });
		return rootEntity;
	}

	entt::entity PrefabFactory::addChildBox(entt::entity parent,
		glm::vec3 parentPosition,
		glm::quat parentRotation,
		glm::vec3 localPosition,
		glm::vec3 size,
		glm::vec4 color,
		bool withCollider) {
		// Compose the absolute transform up front so the static collider is
		// created at the right spot on the very first physics frame.
		const auto absolutePosition = parentPosition + parentRotation * localPosition;
		auto childEntity = createBoxVisual(localPosition, glm::identity<glm::quat>(), size, color);

		auto &childNode = registry.get<Nodes::Components::Node>(childEntity);
		childNode.parent = parent;
		auto &parentNode = registry.get<Nodes::Components::Node>(parent);
		parentNode.children.push_back(childEntity);

		auto &absolute = registry.get<Spatials::Components::Spatial<Spatials::Components::Absolute>>(childEntity);
		absolute.position = glm::vec4(absolutePosition, 1.0f);
		absolute.rotation = parentRotation;
		absolute.scale = glm::vec4(size, 0.0f);

		if (withCollider)
			addStaticBoxBody(childEntity, size);
		return childEntity;
	}

	entt::entity PrefabFactory::instantiateStairs(const PrefabDef &definition, bool withColliders) {
		const auto root = createGroupRoot(definition.position, definition.rotation);
		constexpr glm::vec4 color{ 0.5f, 0.45f, 0.42f, 1.0f };
		const auto size = definition.size;
		// Solid stacked steps ~0.25 high climbing along -Z (the editor forward).
		const int stepCount = std::clamp(static_cast<int>(std::round(size.y / 0.25f)), 2, 24);
		const float stepHeight = size.y / static_cast<float>(stepCount);
		const float stepDepth = size.z / static_cast<float>(stepCount);
		for (int step = 0; step < stepCount; step++) {
			const float height = stepHeight * static_cast<float>(step + 1);
			const glm::vec3 stepSize(size.x, height, stepDepth);
			const glm::vec3 localPosition(
				0.0f, height * 0.5f, size.z * 0.5f - stepDepth * (static_cast<float>(step) + 0.5f));
			addChildBox(root, definition.position, definition.rotation, localPosition, stepSize, color, withColliders);
		}
		return root;
	}

	entt::entity PrefabFactory::instantiateArch(const PrefabDef &definition, bool withColliders) {
		const auto root = createGroupRoot(definition.position, definition.rotation);
		constexpr glm::vec4 color{ 0.75f, 0.42f, 0.18f, 1.0f };
		const auto size = definition.size;
		const float legWidth = std::min(0.25f * size.x, 0.8f);
		const float lintelHeight = std::min(0.3f * size.y, 0.8f);
		const float legHeight = size.y - lintelHeight;
		const float legOffset = (size.x - legWidth) * 0.5f;
		addChildBox(root, definition.position, definition.rotation,
			{ -legOffset, legHeight * 0.5f, 0.0f }, { legWidth, legHeight, size.z }, color, withColliders);
		addChildBox(root, definition.position, definition.rotation,
			{ legOffset, legHeight * 0.5f, 0.0f }, { legWidth, legHeight, size.z }, color, withColliders);
		addChildBox(root, definition.position, definition.rotation,
			{ 0.0f, size.y - lintelHeight * 0.5f, 0.0f }, { size.x, lintelHeight, size.z }, color, withColliders);
		return root;
	}

	entt::entity PrefabFactory::instantiateCorridor(const PrefabDef &definition, bool withColliders) {
		// Two walls rising from the ground plus a ceiling slab on top: the
		// corridor sits directly on the level's floor (no floor slab of its
		// own - it looked like a fallen ceiling and made a step at the
		// entrance).
		const auto root = createGroupRoot(definition.position, definition.rotation);
		constexpr glm::vec4 ceilingColor{ 0.35f, 0.35f, 0.4f, 1.0f };  // matches the Floor prefab's color
		constexpr glm::vec4 wallColor{ 0.5f, 0.48f, 0.45f, 1.0f };
		const auto size = definition.size;
		constexpr float thickness = 0.3f;
		const float wallHeight = size.y - thickness;
		const float wallOffset = (size.x - thickness) * 0.5f;
		addChildBox(root, definition.position, definition.rotation,
			{ -wallOffset, wallHeight * 0.5f, 0.0f }, { thickness, wallHeight, size.z }, wallColor, withColliders);
		addChildBox(root, definition.position, definition.rotation,
			{ wallOffset, wallHeight * 0.5f, 0.0f }, { thickness, wallHeight, size.z }, wallColor, withColliders);
		addChildBox(root, definition.position, definition.rotation,
			{ 0.0f, size.y - thickness * 0.5f, 0.0f }, { size.x, thickness, size.z }, ceilingColor, withColliders);
		return root;
	}

	entt::entity PrefabFactory::instantiatePointLight(const PrefabDef &definition, bool /*withColliders*/) {
		// Editor-only (game mode consumes lights as data). Still pooled even
		// though Light/PointLight/Spatial store slots now recycle correctly on
		// destroy (see StorageSystem's on_destroy hook): each light also owns
		// 6 shadow-atlas tiles via LightPerspective, and the guillotine
		// allocator has no deallocate() wired up yet (it would need the
		// AllocationId kept on LightPerspective). So destroying a light would
		// still leak atlas space; recycle a parked one instead until that gap
		// is closed.
		auto parkedView = registry.view<Components::ParkedLight>();
		if (parkedView.begin() != parkedView.end()) {
			auto rootEntity = *parkedView.begin();
			registry.remove<Components::ParkedLight>(rootEntity);
			auto &relative = registry.get<Spatials::Components::Spatial<Spatials::Components::Relative>>(rootEntity);
			relative.position = glm::vec4(definition.position, 1.0f);
			auto &light = registry.get<Lights::Components::Light>(rootEntity);
			light.ambientColor = light.diffuseColor = light.specularColor = glm::vec4(256.0f, 256.0f, 256.0f, 1.0f);
			registry.emplace_or_replace<Graphics::SynchronizationState<Lights::Models::Light>>(rootEntity, 4u);
			return rootEntity;
		}
		auto rootEntity = createSphereVisual(definition.position, glm::vec3(0.3f), { 1.0f, 0.95f, 0.6f, 1.0f });
		registry.emplace<Common::Components::Name>(rootEntity, std::string("PointLight"));
		Lights::Systems::PointLightSystem::attachPointLight(registry, rootEntity, glm::vec4(256.0f, 256.0f, 256.0f, 1.0f));
		return rootEntity;
	}

	entt::entity PrefabFactory::instantiate(const PrefabDef &rawDefinition, bool withColliders) {
		// A negative size component can reach here after an accidental gizmo
		// scale-through-zero: LevelSerializer bakes gizmo scale into the saved
		// size for composites (Stairs/Arch/Corridor), so a flipped axis
		// persists across every reload. It isn't a meaningful authored value -
		// Jolt's BoxShape needs positive half-extents, and a composite's
		// internal height math (e.g. Corridor's floor/wall split) assumes a
		// positive size.y - so normalize it away instead of letting it mirror
		// the prefab (floor/ceiling swapped, etc.) forever.
		const PrefabDef definition{
			rawDefinition.type, rawDefinition.position, rawDefinition.rotation, glm::abs(rawDefinition.size)
		};
		const auto *descriptor = prefabRegistry.find(definition.type);
		if (!descriptor)
			throw std::runtime_error("PrefabFactory: unknown prefab type \"" + definition.type + "\"");

		const auto rootEntity = descriptor->construct(*this, definition, withColliders);
		if (rootEntity != entt::null)
			registry.emplace<Components::PrefabInstance>(
				rootEntity, Components::PrefabInstance{ definition.type, definition.size });
		return rootEntity;
	}

	void PrefabFactory::releaseMeshReference(entt::registry &registry, entt::entity nodeMeshEntity) {
		// entt fires on_destroy before the component is actually removed, so
		// the NodeMesh being torn down is still readable here.
		const auto meshEntity = registry.get<Nodes::Components::NodeMesh>(nodeMeshEntity).meshEntity;
		if (!registry.valid(meshEntity) || !registry.all_of<Common::Components::ReferenceCount>(meshEntity))
			return;

		auto &meshReferenceCount = registry.get<Common::Components::ReferenceCount>(meshEntity);
		if (--meshReferenceCount.count > 0)
			return;

		// Last instance gone: release the mesh's material the same way (a
		// dedicated 1:1 pairing today, but refcounted so a future shared
		// material does not get destroyed out from under a sibling mesh),
		// forget any color-cache entry pointing at the mesh, then destroy it.
		// Destroying the material fires the generic StorageSystem hook that
		// recycles its GPU store slot; the mesh's own Mesh-model slot (holding
		// materialItemLocation) is recycled the same way.
		if (const auto *materialReference = registry.try_get<Materials::Components::MaterialReference>(meshEntity)) {
			const auto materialEntity = materialReference->materialEntity;
			if (registry.valid(materialEntity) && registry.all_of<Common::Components::ReferenceCount>(materialEntity)) {
				auto &materialReferenceCount = registry.get<Common::Components::ReferenceCount>(materialEntity);
				if (--materialReferenceCount.count == 0)
					registry.destroy(materialEntity);
			}
		}
		std::erase_if(cubeMeshCache, [meshEntity](const auto &entry) { return entry.second == meshEntity; });
		std::erase_if(sphereMeshCache, [meshEntity](const auto &entry) { return entry.second == meshEntity; });
		registry.destroy(meshEntity);
	}
}  // namespace drk::Game::Prefabs
