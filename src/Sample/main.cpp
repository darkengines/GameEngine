#define GLM_ENABLE_EXPERIMENTAL

#include <optional>
#include <string>

#include "../Game/Applications/GameExtensions.hpp"
#include "SampleGame.hpp"

// drksample [level.json]
int main(int argc, char **argv) {
	std::optional<std::string> levelPath;
	if (argc > 1)
		levelPath = std::string(argv[1]);

	using drk::Sample::SampleGame;
	return drk::Game::Applications::runGameApplication<SampleGame>(
		[&](SampleGame &game) { game.setLevelPath(levelPath); });
}
