#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "Components/Extremity.hpp"

namespace drk::Assets {
	// Human-authored sidecar (e.g. arachnotron.import.json, sitting next to
	// the source .glb/.fbx - never part of the shipped output tree) that
	// supplies the gameplay intent a source model has no concept of: which
	// bones are IK chain ends, which are named weapon/prop sockets, and
	// which form a same-shaped, count-based group. Bone names/patterns are
	// resolved against the exported skeleton once, at export time - the
	// shipped native format never re-does fuzzy name matching at load time.
	struct ImportConfig {
		struct ExtremityConfig {
			std::string boneName;
			int chainLength = 2;
			std::string role;
			Components::IkSolverMode solverMode = Components::IkSolverMode::Fabrik;
		};
		struct TentacleSetConfig {
			std::string name;
			std::string boneNamePattern;  // "{n}" substituted with 0..count-1
			int count = 0;
			int chainLength = 2;
			std::string role;
			Components::IkSolverMode solverMode = Components::IkSolverMode::Fabrik;
		};
		struct AttachmentPointConfig {
			std::string name;
			std::string boneName;
		};

		std::vector<ExtremityConfig> extremities;
		std::vector<TentacleSetConfig> tentacleSets;
		std::vector<AttachmentPointConfig> attachmentPoints;

		static ImportConfig fromFile(const std::filesystem::path &path);
	};
}  // namespace drk::Assets
