#include "SkeletalIk.hpp"

#include <algorithm>
#include <cmath>

#include "../../Nodes/Components/Node.hpp"
#include "../../Spatials/Components/Spatial.hpp"
#include "../../Spatials/Systems/SpatialSystem.hpp"

namespace drk::Game::Systems {
	namespace {
		using drk::Spatials::Components::Relative;
		using drk::Spatials::Components::Spatial;

		// FABRIK (Forward And Backward Reaching IK): alternates pinning the
		// tip to the target and re-anchoring every segment to its fixed
		// length backward toward the root, then pinning the root back to
		// its fixed position and re-anchoring forward - converges in a
		// handful of iterations, warm-started from last frame's solved
		// positions (worldPos already holds them on entry).
		void solveFabrik(std::vector<glm::vec3> &worldPos,
			const std::vector<float> &segmentLengths,
			glm::vec3 target,
			int iterations) {
			const auto n = static_cast<int>(worldPos.size()) - 1;
			const auto root = worldPos[0];

			float totalLength = 0.0f;
			for (auto length : segmentLengths)
				totalLength += length;

			const float rootToTarget = glm::length(target - root);
			if (rootToTarget >= totalLength) {
				// Unreachable: fully extend in a straight line toward the
				// target instead of iterating toward a solution that
				// doesn't exist.
				const auto direction =
					rootToTarget > 0.0001f ? (target - root) / rootToTarget : glm::vec3(0.0f, 0.0f, 1.0f);
				glm::vec3 cursor = root;
				for (int i = 0; i < n; i++) {
					cursor += direction * segmentLengths[i];
					worldPos[i + 1] = cursor;
				}
				return;
			}

			constexpr float epsilon = 0.0005f;
			for (int iter = 0; iter < iterations; iter++) {
				worldPos[n] = target;
				for (int i = n - 1; i >= 0; i--) {
					const auto direction = glm::normalize(worldPos[i] - worldPos[i + 1]);
					worldPos[i] = worldPos[i + 1] + direction * segmentLengths[i];
				}
				worldPos[0] = root;
				for (int i = 1; i <= n; i++) {
					const auto direction = glm::normalize(worldPos[i] - worldPos[i - 1]);
					worldPos[i] = worldPos[i - 1] + direction * segmentLengths[i - 1];
				}
				if (glm::distance(worldPos[n], target) < epsilon)
					break;
			}
		}

		// CCD (Cyclic Coordinate Descent), formulated in position space so
		// it shares the same worldPos[] output shape as FABRIK: each pass
		// rotates every joint (root to tip) just enough to swing the
		// current effector position toward the target, carrying every
		// downstream joint along with it.
		void solveCcd(std::vector<glm::vec3> &worldPos,
			const std::vector<float> &segmentLengths,
			glm::vec3 target,
			int iterations) {
			const auto n = static_cast<int>(worldPos.size()) - 1;
			constexpr float epsilon = 0.0005f;

			for (int iter = 0; iter < iterations; iter++) {
				for (int i = 0; i < n; i++) {
					const auto pivot = worldPos[i];
					const auto toEffector = worldPos[n] - pivot;
					const auto toTarget = target - pivot;
					const float effectorLength = glm::length(toEffector);
					const float targetLength = glm::length(toTarget);
					if (effectorLength < 0.0001f || targetLength < 0.0001f)
						continue;

					const auto delta = glm::rotation(toEffector / effectorLength, toTarget / targetLength);
					for (int j = i + 1; j <= n; j++)
						worldPos[j] = pivot + delta * (worldPos[j] - pivot);
				}
				if (glm::distance(worldPos[n], target) < epsilon)
					break;
			}

			// Re-enforce exact segment lengths - CCD's per-joint rotations
			// preserve them algebraically, but re-snapping guards against
			// floating-point drift over many frames.
			for (int i = 0; i < n; i++) {
				const auto direction = glm::normalize(worldPos[i + 1] - worldPos[i]);
				worldPos[i + 1] = worldPos[i] + direction * segmentLengths[i];
			}
		}
	}  // namespace

	std::tuple<glm::vec3, glm::quat, glm::vec3> computeCurrentWorldTransform(entt::registry &registry, entt::entity entity) {
		std::vector<entt::entity> chain;
		for (auto current = entity; current != entt::null; current = registry.get<Nodes::Components::Node>(current).parent)
			chain.push_back(current);

		glm::vec3 position(0.0f);
		glm::quat rotation = glm::identity<glm::quat>();
		glm::vec3 scale(1.0f);
		for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
			const auto &relative = registry.get<Spatial<Relative>>(*it);
			position += rotation * (scale * glm::vec3(relative.position));
			rotation = rotation * relative.rotation;
			scale *= glm::vec3(relative.scale);
		}
		return { position, rotation, scale };
	}

	void solveIkChain(entt::registry &registry,
		const std::vector<entt::entity> &chainBonesTipToRoot,
		entt::entity rootParentEntity,
		glm::vec3 rootWorldPosition,
		glm::quat rootWorldRotation,
		glm::vec3 rootWorldScale,
		glm::vec3 targetWorldPosition,
		IkSolverMode mode,
		int iterations) {
		const auto n = static_cast<int>(chainBonesTipToRoot.size());
		if (n == 0)
			return;

		// bone AT worldPos[k] (k=1..n) is chainBonesTipToRoot[n-k];
		// worldPos[0] is the fixed anchor (rootParentEntity).
		auto boneAtPosition = [&](int k) { return chainBonesTipToRoot[static_cast<size_t>(n - k)]; };

		// Gather current (pre-solve) world positions root-to-tip, walking
		// forward through each bone's own current local rotation/position/
		// scale - this warm-starts the iterative solve from last frame's
		// result (or bind pose, on the very first frame).
		std::vector<glm::vec3> worldPos(static_cast<size_t>(n) + 1);
		std::vector<float> segmentLengths(static_cast<size_t>(n));
		worldPos[0] = rootWorldPosition;
		glm::quat accumulatedRotation = rootWorldRotation;
		glm::vec3 accumulatedScale = rootWorldScale;
		glm::vec3 accumulatedPosition = rootWorldPosition;
		for (int k = 1; k <= n; k++) {
			const auto &relative = registry.get<Spatial<Relative>>(boneAtPosition(k));
			const auto scaledLocalOffset = accumulatedScale * glm::vec3(relative.position);
			segmentLengths[static_cast<size_t>(k - 1)] = glm::length(scaledLocalOffset);
			accumulatedPosition += accumulatedRotation * scaledLocalOffset;
			accumulatedRotation = accumulatedRotation * relative.rotation;
			accumulatedScale *= glm::vec3(relative.scale);
			worldPos[static_cast<size_t>(k)] = accumulatedPosition;
		}

		if (mode == IkSolverMode::Fabrik)
			solveFabrik(worldPos, segmentLengths, targetWorldPosition, iterations);
		else
			solveCcd(worldPos, segmentLengths, targetWorldPosition, iterations);

		// Extract rotations: for k=1..n, the bone AT worldPos[k-1] (its
		// parent joint) needs a new rotation so its child - the bone AT
		// worldPos[k] - lands at the solved position. The bone at
		// worldPos[n] (the Extremity itself, chainBonesTipToRoot[0]) is a
		// leaf: nothing depends on its own rotation, so it is left
		// untouched.
		//
		// Two running values carry across iterations, both representing
		// state as of *before* this iteration's update:
		// - ownerCurrentWorldRotation: ownerBone's own current world
		//   rotation (needed to know where its child currently sits).
		// - ownerParentWorldRotation: the world rotation of ownerBone's
		//   *parent* (needed to turn ownerBone's new world rotation back
		//   into a local one - Relative.rotation is always parent-local).
		// Backed out algebraically (rootWorldRotation = parentWorldRotation
		// * rootParentEntity's own local rotation) instead of reading a
		// cached Spatial<Absolute> - see the note on rootWorldPosition/
		// rootWorldRotation above for why.
		glm::quat ownerCurrentWorldRotation = rootWorldRotation;
		glm::quat ownerParentWorldRotation =
			rootWorldRotation * glm::inverse(registry.get<Spatial<Relative>>(rootParentEntity).rotation);

		for (int k = 1; k <= n; k++) {
			const auto ownerBone = (k == 1) ? rootParentEntity : boneAtPosition(k - 1);
			const auto childBone = boneAtPosition(k);
			const auto &childRelative = registry.get<Spatial<Relative>>(childBone);

			const auto localBindOffset = glm::vec3(childRelative.position);
			const float localBindLength = glm::length(localBindOffset);
			const auto newWorldDelta = worldPos[static_cast<size_t>(k)] - worldPos[static_cast<size_t>(k - 1)];
			const float newWorldLength = glm::length(newWorldDelta);
			if (localBindLength < 0.0001f || newWorldLength < 0.0001f) {
				// Degenerate segment: ownerBone's rotation is left as-is,
				// but childBone (next iteration's owner) still needs its
				// own (unmodified) local rotation composed on top to keep
				// the running world-rotation trackers correct.
				ownerParentWorldRotation = ownerCurrentWorldRotation;
				ownerCurrentWorldRotation = ownerCurrentWorldRotation * childRelative.rotation;
				continue;
			}

			const auto oldWorldDirection = ownerCurrentWorldRotation * (localBindOffset / localBindLength);
			const auto newWorldDirection = newWorldDelta / newWorldLength;
			const auto delta = glm::rotation(oldWorldDirection, newWorldDirection);
			const auto ownerNewWorldRotation = glm::normalize(delta * ownerCurrentWorldRotation);

			auto &ownerRelative = registry.get<Spatial<Relative>>(ownerBone);
			ownerRelative.rotation = glm::normalize(glm::inverse(ownerParentWorldRotation) * ownerNewWorldRotation);
			Spatials::Systems::SpatialSystem::makeDirty(registry, ownerBone);

			// Next iteration's owner is this iteration's childBone: its
			// parent (for local-rotation conversion) is this ownerBone's
			// *new* world rotation, and its own current world rotation is
			// that composed with its own (still-unmodified) local rotation.
			ownerParentWorldRotation = ownerNewWorldRotation;
			ownerCurrentWorldRotation = ownerNewWorldRotation * childRelative.rotation;
		}
	}
}  // namespace drk::Game::Systems
