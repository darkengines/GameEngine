#pragma once

#include <cstdint>
#include <entt/entt.hpp>

#include "../../Buffers/Resources/BufferResourceManager.hpp"
#include "../../Devices/DeviceContext.hpp"
#include "../../Engine/EngineState.hpp"

namespace drk::Graphics::Systems {
	struct GpuResourceStats {
		float fps = 0.0f;
		uint64_t vramUsedBytes = 0;
		uint64_t vramBudgetBytes = 0;
		// Vertex/index geometry buffers (a lower bound: mesh uploads batch
		// several meshes into one VkBuffer, see BufferResourceManager).
		uint32_t vertexIndexBufferCount = 0;
		uint32_t textureCount = 0;
		// Store<T> SSBOs backing Node/Spatial/Material/Mesh/Light/... models,
		// summed across every frame-in-flight's own copy.
		uint32_t objectBufferCount = 0;
		// UniformStore<T> SSBOs backing per-draw records (MeshDraw,
		// ShadowMeshDraw, FrustumDraw...), same per-frame summation.
		uint32_t drawBufferCount = 0;
		// Live NodeMesh instances - the entity-level number that should climb
		// with placed/spawned objects and fall back down when they're cleared.
		uint32_t meshInstanceCount = 0;
	};

	// Cheap-enough-to-call-every-frame snapshot of GPU resource counts, built
	// specifically to make leaks visible while iterating on entity/resource
	// lifecycle: a count that keeps climbing after Clear level or a wave reset
	// is a leak, one that comes back down is the fix holding. Shared by both
	// the drk editor and drkgame (see the ImGui overlay in Root and the
	// bitmap-digit overlay in Game respectively - drkgame has no text
	// rendering primitive of its own).
	class GpuStatsSystem {
		public:
			GpuStatsSystem(
				const Devices::DeviceContext &deviceContext,
				Engine::EngineState &engineState,
				entt::registry &registry,
				Buffers::Resources::BufferResourceManager &bufferResourceManager
			);
			// Call once per rendered frame with this frame's delta time.
			void update(float deltaTime);
			const GpuResourceStats &getStats() const { return stats; }

		protected:
			const Devices::DeviceContext &deviceContext;
			Engine::EngineState &engineState;
			entt::registry &registry;
			Buffers::Resources::BufferResourceManager &bufferResourceManager;
			GpuResourceStats stats;
			float smoothedFps = 0.0f;
	};
}  // namespace drk::Graphics::Systems
