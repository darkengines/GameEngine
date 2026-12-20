# Minimal example game (see docs/NewGame.md). Copy this directory to start
# a new game.
add_executable(drksample
	${CMAKE_CURRENT_LIST_DIR}/main.cpp
)
target_link_libraries(drksample PRIVATE drkengine)
