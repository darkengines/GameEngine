#pragma once
#include <vector>

#include "./MeshAnimation.hpp"
#include "./MeshMorphAnimation.hpp"
#include "./NodeAnimation.hpp"

namespace drk::Animations::Components {
	struct Animation {
		double start = .0f;
		double duration;
		double ticksPerSecond;
		std::vector<NodeAnimation> nodeAnimations;
		std::vector<MeshAnimation> meshAnimations;
		std::vector<MeshMorphAnimation> meshMorphAnimations;

		// Per-clip-instance playback/blend state, driven by the editor's
		// Animations panel (Root::renderAnimations) and consumed by
		// AnimationSystem::updateAnimations. Defaults to not-playing so a
		// freshly instantiated model loads in bind pose instead of
		// auto-looping - previously any Animation entity created at all was
		// unconditionally driven off the global engine clock every frame.
		bool playing = false;
		bool loop = true;
		double time = 0.0;  // seconds, this clip's own playhead - not the engine clock
		float speed = 1.0f;
		float weight = 1.0f;  // blend weight, normalized per-bone against other active clips
	};
}  // namespace drk::Animations::Components
