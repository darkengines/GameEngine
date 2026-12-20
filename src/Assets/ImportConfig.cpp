#include "ImportConfig.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace drk::Assets {
	namespace {
		Components::IkSolverMode parseSolverMode(const std::string &value) {
			return value == "ccd" ? Components::IkSolverMode::Ccd : Components::IkSolverMode::Fabrik;
		}
	}  // namespace

	ImportConfig ImportConfig::fromFile(const std::filesystem::path &path) {
		std::ifstream file(path);
		if (!file.is_open())
			throw std::runtime_error("ImportConfig: failed to open \"" + path.string() + "\"");
		nlohmann::json json;
		file >> json;

		ImportConfig config;
		for (const auto &extremityJson : json.value("extremities", nlohmann::json::array()))
			config.extremities.push_back({
				.boneName = extremityJson.value("boneName", std::string()),
				.chainLength = extremityJson.value("chainLength", 2),
				.role = extremityJson.value("role", std::string()),
				.solverMode = parseSolverMode(extremityJson.value("solverMode", std::string("fabrik"))),
			});
		for (const auto &tentacleSetJson : json.value("tentacleSets", nlohmann::json::array()))
			config.tentacleSets.push_back({
				.name = tentacleSetJson.value("name", std::string()),
				.boneNamePattern = tentacleSetJson.value("boneNamePattern", std::string()),
				.count = tentacleSetJson.value("count", 0),
				.chainLength = tentacleSetJson.value("chainLength", 2),
				.role = tentacleSetJson.value("role", std::string()),
				.solverMode = parseSolverMode(tentacleSetJson.value("solverMode", std::string("fabrik"))),
			});
		for (const auto &attachmentPointJson : json.value("attachmentPoints", nlohmann::json::array()))
			config.attachmentPoints.push_back({
				.name = attachmentPointJson.value("name", std::string()),
				.boneName = attachmentPointJson.value("boneName", std::string()),
			});
		return config;
	}
}  // namespace drk::Assets
