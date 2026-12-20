# The doomlike: wave-survival FPS (executable name kept as drkgame).
add_executable(drkgame
	${CMAKE_CURRENT_LIST_DIR}/main.cpp
	${CMAKE_CURRENT_LIST_DIR}/Applications/Game.cpp
	${CMAKE_CURRENT_LIST_DIR}/Behaviors/CentipedeBehaviorSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Behaviors/RusherBehaviorSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Behaviors/ShooterBehaviorSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Behaviors/WalkerBehaviorSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Controllers/GameInputController.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/EnemySystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/HudSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/PickupSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/PlayerSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/RunnerSystem.cpp
	${CMAKE_CURRENT_LIST_DIR}/Systems/WaveSystem.cpp
)
target_link_libraries(drkgame PRIVATE drkengine)
