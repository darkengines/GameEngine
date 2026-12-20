#define GLM_ENABLE_EXPERIMENTAL

#include <optional>
#include <string>

#include "../Game/Applications/GameExtensions.hpp"
#include "Applications/Game.hpp"

// drkgame [level.json] [--runner]
int main(int argc, char **argv) {
	std::optional<std::string> levelPath;
	bool runnerMode = false;
	for (int index = 1; index < argc; index++) {
		const std::string argument(argv[index]);
		if (argument == "--runner")
			runnerMode = true;
		else
			levelPath = argument;
	}

	using drk::Game::Applications::Game;
	return drk::Game::Applications::runGameApplication<Game>([&](Game &game) {
		game.setLevelPath(levelPath);
		game.setRunnerMode(runnerMode);
	});
}
