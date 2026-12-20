#pragma once
#include <cmath>
#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../../Devices/BufferViewState.hpp"
#include "../../Devices/Device.hpp"
#include "../../Devices/DeviceContext.hpp"
#include "../../Engine/DescriptorSetAllocator.hpp"
#include "../../Engine/DescriptorSetLayoutCache.hpp"
#include "../../Engine/EngineState.hpp"
#include "../../Meshes/Components/Mesh.hpp"
#include "../../Meshes/Components/MeshBufferView.hpp"
#include "../../Nodes/Components/NodeMesh.hpp"
#include "../../Nodes/Models/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Models/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"
#include "../../Stores/Models/StoreItemLocation.hpp"
#include "../Components/Animation.hpp"
#include "../Components/Bone.hpp"
#include "../Components/BoneCollection.hpp"
#include "../Components/BoneInstanceWeightBufferView.hpp"
#include "../Components/NodeAnimation.hpp"
#include "../Components/RootBoneInstanceReference.hpp"
#include "../Components/Skinned.hpp"
#include "../Components/SkinnedMeshInstance.hpp"
#include "../Components/VertexWeightInstance.hpp"
#include "../Models/BoneInstanceWeight.hpp"
#include "../Models/BoneMesh.hpp"
#include "../Models/BoneSpatial.hpp"
#include "../Models/SkinnedVertexRange.hpp"
#include "../Pipelines/SkinningPipeline.hpp"
#include "../Resources/AnimationResourceManager.hpp"

namespace drk::Animations::Systems {
	class AnimationSystem {
		protected:
			entt::registry& registry;
			Devices::DeviceContext& deviceContext;
			Engine::EngineState& engineState;
			Animations::Resources::AnimationResourceManager& animationResourceManager;
			Pipelines::SkinningPipeline& skinningPipeline;

		public:
			AnimationSystem(entt::registry& registry,
				Devices::DeviceContext& deviceContext,
				Engine::EngineState& engineState,
				Animations::Resources::AnimationResourceManager& animationResourceManager,
				Pipelines::SkinningPipeline& skinningPipeline)
				: registry(registry),
				  deviceContext(deviceContext),
				  engineState(engineState),
				  animationResourceManager(animationResourceManager),
				  skinningPipeline(skinningPipeline) {}
			void storeMeshes() {
				auto view = registry.view<Nodes::Components::NodeMesh, Animations::Components::Skinned>(
						entt::exclude<Components::SkinnedBufferView>);
				std::vector<Devices::BufferView> vertexBufferViews;
				std::vector<entt::entity> entities;
				view.each(
					[&](entt::entity objectMeshEntity, const Nodes::Components::NodeMesh& nodeMesh) {
						const auto& meshBufferView = registry.get<Meshes::Components::MeshBufferView>(nodeMesh.meshEntity);
						vertexBufferViews.emplace_back(meshBufferView.VertexBufferView);
						entities.emplace_back(objectMeshEntity);
					});
				if (entities.size() > 0) {
					const auto& skinnedBufferViews = animationResourceManager.createSkinnedMesh(entities, vertexBufferViews);
					for (const auto& skinnedBufferView : skinnedBufferViews) {
						registry.emplace<Components::SkinnedBufferView>(skinnedBufferView.second, skinnedBufferView.first);
					}
				}
			}

			void createSkinnedMeshInstanceResources(uint32_t frameIndex) {
				auto skinnedMeshInstances =
					registry.view<Components::SkinnedMeshInstance, Nodes::Components::NodeMesh, Components::SkinnedBufferView>(
						entt::exclude<Components::BoneInstanceWeightBufferView>);

				std::vector<entt::entity> entities;
				std::vector<std::vector<Models::BoneInstanceWeight>> boneInstanceWeightBuffers;
				std::vector<std::vector<Models::SkinnedVertexRange>> skinnedVertexRangeBuffers;
				std::vector<Devices::BufferView> vertexBufferViews;

				skinnedMeshInstances.each(
					[&](entt::entity entity,
						const Components::SkinnedMeshInstance& skinnedMeshInstance,
						const Nodes::Components::NodeMesh& nodeMesh,
						const Components::SkinnedBufferView& skinnedBufferView) {
						const auto& meshBufferView = registry.get<Meshes::Components::MeshBufferView>(nodeMesh.meshEntity);
						vertexBufferViews.emplace_back(meshBufferView.VertexBufferView);

						entities.emplace_back(entity);
						std::vector<Models::BoneInstanceWeight> boneInstanceWeights(skinnedMeshInstance.skinnedVertices.size());
						std::transform(skinnedMeshInstance.skinnedVertices.begin(),
					skinnedMeshInstance.skinnedVertices.end(),
					boneInstanceWeights.data(),
					[&](const Components::VertexWeightInstance& vertexWeightInstance) {
						// Defensive: these StoreItem<T>s are normally created
						// by this same frame's earlier, sequential "Store
						// allocation" pass, but a bone entity that hasn't been
						// through it yet (or was destroyed/recycled between
						// when skinnedVertices was populated and now) makes
						// registry.get<T> undefined behavior - not an
						// exception, a read of whatever memory happens to sit
						// where the component array's next slot would be.
						// Found via "the game doesn't start": an intermittent,
						// Release-only, debugger-resistant segfault landing
						// here, confirmed with a symbolized in-process stack
						// trace (Game/main.cpp gained the same crash
						// diagnostics drk.exe already had, specifically
						// because this bug is masked almost every time under
						// an attached debugger - 14+ cdb attempts across two
						// build configs never caught it, while direct runs
						// crashed 60-100% of the time). try_get + a
						// zero-valued fallback turns a process crash into, at
						// worst, one frame of a skinned mesh's vertices
						// binding to bone slot 0 - the deeper reason the bone
						// entity isn't ready yet is a separate, pre-existing
						// animation-pipeline question not chased down here,
						// but a stale/wrong bone weight for a single frame is
						// a vastly preferable failure mode to taking the
						// whole game down.
						const auto *boneInstanceStoreItem =
							registry.try_get<Stores::StoreItem<Nodes::Models::Node>>(vertexWeightInstance.boneInstanceEntity);
						const auto *boneSpatialStoreItem =
							registry.try_get<Stores::StoreItem<Models::BoneSpatial>>(vertexWeightInstance.boneInstanceEntity);
						const auto *boneStoreItem =
							registry.try_get<Stores::StoreItem<Models::BoneMesh>>(vertexWeightInstance.boneEntity);
						if (!boneInstanceStoreItem || !boneSpatialStoreItem || !boneStoreItem)
							return Models::BoneInstanceWeight{};
						return Models::BoneInstanceWeight{
							.boneInstanceStoreItemLocation = boneInstanceStoreItem->frameStoreItems[frameIndex],
							.boneInstanceSpatialStoreItemLocation = boneSpatialStoreItem->frameStoreItems[frameIndex],
							.boneMeshStoreItemLocation = boneStoreItem->frameStoreItems[frameIndex],
							.weight = vertexWeightInstance.weight };
					});
						boneInstanceWeightBuffers.emplace_back(std::move(boneInstanceWeights));
					});

				if (!boneInstanceWeightBuffers.empty()) {
					std::vector<std::span<Models::BoneInstanceWeight>> boneInstanceWeightBufferSpans(boneInstanceWeightBuffers.size());
					std::transform(boneInstanceWeightBuffers.begin(),
						boneInstanceWeightBuffers.end(),
						boneInstanceWeightBufferSpans.data(),
						[](auto& boneInstanceWeights) { return std::span(boneInstanceWeights.begin(), boneInstanceWeights.end()); });
					auto boneInstanceWeightBufferViews =
						animationResourceManager.createBoneInstanceWeightBufferViews(boneInstanceWeightBufferSpans);

					for (auto entityIndex = 0; entityIndex < entities.size(); entityIndex++) {
						registry.emplace<Components::BoneInstanceWeightBufferView>(
							entities[entityIndex], boneInstanceWeightBufferViews[entityIndex]);
					}

					auto skinnedWeightedMeshInstances = registry.view<Components::SkinnedMeshInstance,
						 Nodes::Components::NodeMesh,
						 Components::SkinnedBufferView,
						 Components::BoneInstanceWeightBufferView>(entt::exclude<Components::SkinnedVertexRangeBufferView>);

					skinnedWeightedMeshInstances.each(
						[&](entt::entity entity,
							const Components::SkinnedMeshInstance& skinnedMeshInstance,
							const Nodes::Components::NodeMesh& nodeMesh,
							const Components::SkinnedBufferView& skinnedBufferView,
							const Components::BoneInstanceWeightBufferView& boneInstanceWeightBufferView) {
							const auto& meshBufferView = registry.get<Meshes::Components::MeshBufferView>(nodeMesh.meshEntity);
							vertexBufferViews.emplace_back(meshBufferView.VertexBufferView);

							std::vector<Models::SkinnedVertexRange> skinnedVertexRanges(skinnedMeshInstance.skinnedVertexRanges.size());
							std::transform(skinnedMeshInstance.skinnedVertexRanges.begin(),
						skinnedMeshInstance.skinnedVertexRanges.end(),
						skinnedVertexRanges.data(),
						[&](const Components::SkinnedVertexRange& skinnedVertexRange) {
							// Single-buffered on purpose for now: the ranges, the
							// compute descriptor binding and the draw consumption all
							// target copy 0 (see SkinningPipeline::bind and
							// MeshSystem::emitDraws); the updateSkins barriers order
							// access across frames. Proper per-frame double buffering
							// comes with the pose-pipeline rework.
							return Models::SkinnedVertexRange{ .vertexBufferIndex = skinnedBufferView.bufferArrayElement,
									.vertexBufferItemOffset =
										static_cast<uint32_t>(skinnedBufferView.bufferView.byteOffset / sizeof(Meshes::Vertex)),
									.vertexIndex = skinnedVertexRange.vertexIndex,
									.skinnedVertexBufferIndex = skinnedBufferView.frameSkinnedBufferArrayElements[0],
									.skinnedVertexBufferItemOffset = static_cast<uint32_t>(
											skinnedBufferView.frameSkinnedBufferViews[0].byteOffset / sizeof(Meshes::Vertex)),
									.skinnedVertexIndex = skinnedVertexRange.vertexIndex,
									.vertexWeightBufferIndex = boneInstanceWeightBufferView.bufferIndex,
									.vertexWeightBufferItemOffset = static_cast<uint32_t>(
											boneInstanceWeightBufferView.bufferView.byteOffset / sizeof(Models::BoneInstanceWeight)),
									.vertexWeightIndex = skinnedVertexRange.weightOffset,
									.vertexWeightCount = skinnedVertexRange.weightCount };
						});
							skinnedVertexRangeBuffers.emplace_back(std::move(skinnedVertexRanges));
						});
					std::vector<std::span<Models::SkinnedVertexRange>> skinnedVertexRangeBufferSpans(skinnedVertexRangeBuffers.size());
					std::transform(skinnedVertexRangeBuffers.begin(),
						skinnedVertexRangeBuffers.end(),
						skinnedVertexRangeBufferSpans.data(),
						[](auto& skinnedVertexRangeBuffer)
						{ return std::span(skinnedVertexRangeBuffer.begin(), skinnedVertexRangeBuffer.end()); });
					auto result = animationResourceManager.createSkinnedVertexRangeBufferViews(skinnedVertexRangeBufferSpans);
					for (auto entityIndex = 0; entityIndex < entities.size(); entityIndex++) {
						registry.emplace<Components::SkinnedVertexRangeBufferView>(
							entities[entityIndex], result[entityIndex].bufferView, result[entityIndex].bufferIndex);
					}
				}
			}

			void updateSkins(vk::CommandBuffer commandBuffer) {
				auto view = registry.view<Components::SkinnedVertexRangeBufferView>();
				if (view.begin() == view.end())
					return;

				// The skinned vertex buffers are read as vertex input by earlier
				// submissions (previous frames) and by this frame's render pass
				// after the dispatches; both hazards need explicit barriers.
				vk::MemoryBarrier computeWriteBarrier{
					.srcAccessMask = vk::AccessFlagBits::eNone,
					.dstAccessMask = vk::AccessFlagBits::eShaderWrite,
				};
				commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eVertexInput,
					vk::PipelineStageFlagBits::eComputeShader,
					{},
					{ computeWriteBarrier },
					{},
					{});

				skinningPipeline.bind(commandBuffer);
				view.each(
					[&commandBuffer, this](
						entt::entity entity, const Components::SkinnedVertexRangeBufferView& skinnedVertexRangeBufferView) {
						auto rangeCount = static_cast<uint32_t>(
								skinnedVertexRangeBufferView.bufferView.byteLength / sizeof(Models::SkinnedVertexRange));
						auto itemOffset = static_cast<uint32_t>(
								skinnedVertexRangeBufferView.bufferView.byteOffset / sizeof(Models::SkinnedVertexRange));
						auto dispatchCount = (int)std::ceil(rangeCount / 32.0f);
						skinningPipeline.setOptions(commandBuffer, { skinnedVertexRangeBufferView.bufferIndex, itemOffset, rangeCount });
						commandBuffer.dispatch(dispatchCount, 1, 1);
					});

				vk::MemoryBarrier vertexReadBarrier{
					.srcAccessMask = vk::AccessFlagBits::eShaderWrite,
					.dstAccessMask = vk::AccessFlagBits::eVertexAttributeRead,
				};
				commandBuffer.pipelineBarrier(vk::PipelineStageFlagBits::eComputeShader,
					vk::PipelineStageFlagBits::eVertexInput,
					{},
					{ vertexReadBarrier },
					{},
					{});
			}

			// deltaTime: this frame's duration in seconds (Application passes
			// applicationState.frameTime, the same value every other
			// per-frame system already steps with).
			void updateAnimations(float deltaTime) {
				// Pass 1: advance every playing clip's own local time. This
				// is deliberately not the engine clock - a per-clip playhead
				// is what makes pause/scrub/stop/rename possible from the
				// editor's Animations panel (Root::renderAnimations)
				// instead of every clip auto-looping forever the instant it
				// exists (the old behavior: time was read straight off
				// engineState.getDuration(), with no playing/paused state at
				// all).
				registry.view<Components::Animation>().each([deltaTime](Components::Animation& animation) {
					if (!animation.playing || animation.duration <= 0.0)
						return;
					animation.time += static_cast<double>(deltaTime) * animation.speed;
					if (animation.loop) {
						animation.time = std::fmod(animation.time, animation.duration);
						if (animation.time < 0.0)
							animation.time += animation.duration;
					} else if (animation.time >= animation.duration) {
						animation.time = animation.duration;
						animation.playing = false;
					}
				});

				// Pass 2 (the blending system): gather every active channel
				// per target bone - "active" meaning its owning Animation is
				// playing. A bone with zero active channels is left
				// completely untouched (whatever a procedural system like
				// SkeletalLegRig wrote there stands), which is what lets
				// keyframe playback coexist with IK on a disjoint bone set
				// instead of the two clobbering each other every frame like
				// before. A bone with more than one active channel (either
				// several full-body clips overlapping, or a partial clip
				// like a weapon animation sharing bones with something else)
				// blends by Animation::weight, normalized across just that
				// bone's active channels.
				std::unordered_map<entt::entity, std::vector<entt::entity>> channelsByNode;
				registry.view<Animations::Components::NodeAnimation>().each(
					[this, &channelsByNode](entt::entity nodeAnimationEntity, const Animations::Components::NodeAnimation& nodeAnimation) {
						if (nodeAnimation.nodeEntity == entt::null)
							return;
						if (!registry.get<Components::Animation>(nodeAnimation.animationEntity).playing)
							return;
						channelsByNode[nodeAnimation.nodeEntity].push_back(nodeAnimationEntity);
					});

				for (const auto& [targetNode, channelEntities] : channelsByNode) {
					float totalWeight = 0.0f;
					for (auto channelEntity : channelEntities) {
						const auto& nodeAnimation = registry.get<Animations::Components::NodeAnimation>(channelEntity);
						totalWeight += registry.get<Components::Animation>(nodeAnimation.animationEntity).weight;
					}
					if (totalWeight <= 0.0f)
						totalWeight = 1.0f;

					glm::vec3 blendedPosition(0.0f);
					glm::vec3 blendedScale(0.0f);
					glm::quat firstRotation = glm::identity<glm::quat>();
					glm::quat blendedRotationSum(0.0f, 0.0f, 0.0f, 0.0f);
					bool firstRotationSet = false;

					for (auto channelEntity : channelEntities) {
						const auto& nodeAnimation = registry.get<Animations::Components::NodeAnimation>(channelEntity);
						const auto& animation = registry.get<Components::Animation>(nodeAnimation.animationEntity);
						const float normalizedWeight = animation.weight / totalWeight;

						glm::vec3 position(0.0f);
						glm::vec3 scaling(1.0f);
						glm::quat rotation = glm::identity<glm::quat>();
						// Key times/durations are in Assimp ticks; convert
						// this clip's own local time (seconds) using its
						// tick rate.
						const auto ticksPerSecond = animation.ticksPerSecond != 0.0 ? animation.ticksPerSecond : 25.0;
						update(animation.time * ticksPerSecond, nodeAnimation, animation, position, rotation, scaling);

						blendedPosition += position * normalizedWeight;
						blendedScale += scaling * normalizedWeight;
						if (!firstRotationSet) {
							firstRotation = rotation;
							firstRotationSet = true;
						} else if (glm::dot(firstRotation, rotation) < 0.0f) {
							rotation = -rotation;
						}
						blendedRotationSum += glm::quat(rotation.w * normalizedWeight,
							rotation.x * normalizedWeight,
							rotation.y * normalizedWeight,
							rotation.z * normalizedWeight);
					}
					if (glm::dot(blendedRotationSum, blendedRotationSum) < 1e-12f)
						blendedRotationSum = firstRotation;

					auto& nodeSpatial =
						registry.get_or_emplace<Spatials::Components::Spatial<Spatials::Components::Relative>>(targetNode);
					nodeSpatial.position = glm::vec4(blendedPosition, 1);
					nodeSpatial.rotation = glm::normalize(blendedRotationSum);
					nodeSpatial.scale = glm::vec4(blendedScale, 0);
					Spatials::Systems::SpatialSystem::makeDirty(registry, targetNode);
				}
			}

			void update(double time,
				const Components::NodeAnimation& nodeAnimation,
				const Components::Animation& animation,
				glm::vec3& position,
				glm::quat& rotation,
				glm::vec3& scaling) {
				time = std::fmod(time, animation.duration);

				if (nodeAnimation.positionKeys.size() > 1) {
					auto positionUpperBound = std::upper_bound(nodeAnimation.positionKeys.begin(),
						nodeAnimation.positionKeys.end(),
						time,
						[](double time, const auto& positionKey) { return time < positionKey.time; });
					if (positionUpperBound == nodeAnimation.positionKeys.end()) {
						position = nodeAnimation.positionKeys[nodeAnimation.positionKeys.size() - 1].vector;
					} else if (positionUpperBound != nodeAnimation.positionKeys.begin()) {
						auto currentPositionIndex = std::distance(nodeAnimation.positionKeys.begin(), positionUpperBound) - 1;
						const auto& currentPosition = nodeAnimation.positionKeys[currentPositionIndex];
						const auto& nextPosition = nodeAnimation.positionKeys[currentPositionIndex + 1];
						auto positionTransitionDuration = nextPosition.time - currentPosition.time;
						auto positionTransitionTime = time - currentPosition.time;
						auto positionTransitionProgress = positionTransitionTime / positionTransitionDuration;
						position =
							currentPosition.vector + (nextPosition.vector - currentPosition.vector) * (float)positionTransitionProgress;
					}
				} else {
					position = nodeAnimation.positionKeys[0].vector;
				}

				if (nodeAnimation.rotationKeys.size() > 1) {
					auto rotationUpperBound = std::upper_bound(nodeAnimation.rotationKeys.begin(),
						nodeAnimation.rotationKeys.end(),
						time,
						[](double time, const auto& rotationKey) { return time < rotationKey.time; });
					if (rotationUpperBound == nodeAnimation.rotationKeys.end()) {
						rotation = nodeAnimation.rotationKeys[nodeAnimation.rotationKeys.size() - 1].quat;
					} else if (rotationUpperBound != nodeAnimation.rotationKeys.begin()) {
						auto currentRotationIndex = std::distance(nodeAnimation.rotationKeys.begin(), rotationUpperBound) - 1;
						const auto& currentRotation = nodeAnimation.rotationKeys[currentRotationIndex];
						const auto& nextRotation = nodeAnimation.rotationKeys[currentRotationIndex + 1];
						auto rotationTransitionDuration = nextRotation.time - currentRotation.time;
						auto rotationTransitionTime = time - currentRotation.time;
						auto rotationTransitionProgress = rotationTransitionTime / rotationTransitionDuration;
						rotation = glm::slerp(currentRotation.quat, nextRotation.quat, (float)rotationTransitionProgress);
					}
				} else {
					rotation = nodeAnimation.rotationKeys[0].quat;
				}

				if (nodeAnimation.scalingKeys.size() > 1) {
					auto scaleUpperBound = std::upper_bound(nodeAnimation.scalingKeys.begin(),
						nodeAnimation.scalingKeys.end(),
						time,
						[](double time, const auto& scaleKey) { return time < scaleKey.time; });
					if (scaleUpperBound == nodeAnimation.scalingKeys.end()) {
						scaling = nodeAnimation.scalingKeys[nodeAnimation.scalingKeys.size() - 1].vector;
					} else if (scaleUpperBound != nodeAnimation.scalingKeys.begin()) {
						auto currentScaleIndex = std::distance(nodeAnimation.scalingKeys.begin(), scaleUpperBound) - 1;
						const auto& currentScale = nodeAnimation.scalingKeys[currentScaleIndex];
						const auto& nextScale = nodeAnimation.scalingKeys[currentScaleIndex + 1];
						auto scaleTransitionDuration = nextScale.time - currentScale.time;
						auto scaleTransitionTime = time - currentScale.time;
						auto scaleTransitionProgress = scaleTransitionTime / scaleTransitionDuration;
						scaling = currentScale.vector + (nextScale.vector - currentScale.vector) * (float)scaleTransitionProgress;
					}
				} else {
					scaling = nodeAnimation.scalingKeys[0].vector;
				}
			}
	};
}  // namespace drk::Animations::Systems
