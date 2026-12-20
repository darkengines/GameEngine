#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <algorithm>
#include <glm/glm.hpp>
#include <glm/gtx/norm.hpp>

// Small geometry helpers shared by EnemySystem (pooling/projectiles/hit
// detection) and the per-type behavior classes under Game/Behaviors/. Kept
// in an anonymous namespace (like the rest of this codebase's small
// file-local helpers) so each including TU gets its own internally-linked
// copy - no ODR concerns, no need for `inline`.
namespace drk::Game::Systems {
	namespace {
		// Squared distance from point to segment [a, b]: fast projectiles move
		// several units per substep, a point test would fly through enemies.
		float distance2ToSegment(glm::vec3 point, glm::vec3 a, glm::vec3 b) {
			const auto ab = b - a;
			const float abLength2 = glm::length2(ab);
			if (abLength2 < 0.000001f)
				return glm::distance2(point, a);
			const float t = std::clamp(glm::dot(point - a, ab) / abLength2, 0.0f, 1.0f);
			return glm::distance2(point, a + ab * t);
		}

		glm::vec3 projectOnPlane(glm::vec3 vector, glm::vec3 normal) { return vector - normal * glm::dot(vector, normal); }

		// Centipede body-segment spacing along the head's breadcrumb trail.
		// Shared between EnemySystem::spawn() (seeds the initial trail) and
		// CentipedeBehaviorSystem (positions segments every tick) - the two
		// must agree or segments jump on spawn.
		constexpr float centipedeSegmentSpacing = 0.9f;
	}  // namespace
}  // namespace drk::Game::Systems
