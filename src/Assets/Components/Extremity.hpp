#pragma once

#include <string>

namespace drk::Assets::Components {
	// Which iterative IK algorithm a gameplay solver (see
	// Game::Systems::solveIkChain) should use for this chain - see
	// SkeletalIk.hpp for the tradeoffs. Data-driven per-Extremity rather
	// than a single engine-wide choice, since different chains (a short
	// 2-bone arm vs. a longer leg) may want different solvers.
	enum class IkSolverMode {
		Fabrik,
		Ccd
	};

	// Tags a bone as the *end* of an IK chain (a foot, a hand) - not a bone
	// role by itself, a marker for "gameplay may want to place this precisely
	// against a world target." chainLength counts how many bones (including
	// this one) make up the chain back to its root - the intermediate bones
	// (knee, elbow) need no tag of their own, they come from the skeleton's
	// own parent/child hierarchy, already in the file.
	struct Extremity {
		int chainLength = 2;
		std::string role;  // e.g. "leg", "hand" - free-form, gameplay-defined
		IkSolverMode solverMode = IkSolverMode::Fabrik;
	};
}  // namespace drk::Assets::Components
