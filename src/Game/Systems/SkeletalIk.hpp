#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <glm/glm.hpp>
#include <glm/gtx/quaternion.hpp>
#include <tuple>
#include <vector>

#include "../../Assets/Components/Extremity.hpp"

namespace drk::Game::Systems {
	using Assets::Components::IkSolverMode;

	// Solves a chain of real skeleton bones so its effector reaches
	// targetWorldPosition as closely as the chain's fixed total length
	// allows, writing new Spatial<Relative>.rotation values directly onto
	// the bone instances involved (see SkeletalIk.cpp for the algorithm and
	// which bones end up rotated) - and flagging each one Dirty so
	// SpatialSystem/BoneSpatialSystem propagate the change same frame.
	//
	// chainBonesTipToRoot: the Extremity bone itself, then its parent, then
	// its parent's parent, ... - chainLength entries (see
	// Assets::Components::Extremity), ordered tip-first.
	// rootParentEntity: the bone one level above chainBonesTipToRoot.back() -
	// the fixed anchor this chain solves from; its own rotation IS one of
	// the ones this function writes (it repositions chainBonesTipToRoot.
	// back()), only its *position* is fixed.
	// rootWorldPosition/rootWorldRotation/rootWorldScale: rootParentEntity's
	// own current world transform, freshly composed by the caller from
	// Spatial<Relative> alone (never Spatial<Absolute>/Spatial<Bone> - those
	// are only recomputed once per *rendered* frame by the Taskflow graph,
	// while gameplay fixedUpdate - and this solver - runs once per *physics
	// substep*, possibly several times between propagations; reading the
	// cached Absolute/Bone spatial here would use stale data on every
	// substep after the first). rootWorldScale matters because a loaded
	// model's root is typically non-uniformly rescaled from its raw bind
	// pose (e.g. the arachnotron's ~438-unit-tall source model down to
	// ~1.75m) - bone-local offsets below are read straight off the
	// skeleton's own (unscaled) Spatial<Relative>.position, so that scale
	// has to be carried in from the caller to land targets/lengths in the
	// same units as the rest of the world (physics raycasts, etc).
	//
	// Bone lengths/rest directions are read directly off each bone's
	// current Spatial<Relative>.position, which this function never
	// touches - only rotations change, so it is always exactly the
	// skeleton's fixed bind-pose offset.
	void solveIkChain(entt::registry &registry,
		const std::vector<entt::entity> &chainBonesTipToRoot,
		entt::entity rootParentEntity,
		glm::vec3 rootWorldPosition,
		glm::quat rootWorldRotation,
		glm::vec3 rootWorldScale,
		glm::vec3 targetWorldPosition,
		IkSolverMode mode,
		int iterations = 8);

	// Composes entity's current world position/rotation/scale by walking
	// Nodes::Components::Node.parent up to the root, using only
	// Spatial<Relative> at each level (see solveIkChain's note on why -
	// safe to call multiple times per rendered frame, unlike
	// Spatial<Absolute>/Spatial<Bone>). Scale composes component-wise,
	// matching Spatial<T>'s own convention elsewhere in the engine.
	std::tuple<glm::vec3, glm::quat, glm::vec3> computeCurrentWorldTransform(entt::registry &registry, entt::entity entity);
}  // namespace drk::Game::Systems
