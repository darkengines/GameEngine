#pragma once

#include <array>

#include "../Components/Enemy.hpp"

namespace drk::Game::Systems {
	// Spawn-time tuning per enemy type, mirroring Weapons.hpp's weaponDefs
	// table shape. EnemySystem::spawn() indexes this by
	// static_cast<size_t>(type), so entries must stay in Components::EnemyType
	// declaration order (Rusher, Shooter, Walker, Centipede).
	struct EnemyDef {
		float baseMaxHp;                  // multiplied by the wave's difficultyScale
		float speed;
		bool speedScalesWithDifficulty;   // only the Rusher speeds up with waves
		float speedCap;                   // 0 = uncapped
		float contactDamage;
		float fireCooldownBase;           // 0 = does not fire (melee-only types)
	};

	// clang-format off
	inline constexpr std::array<EnemyDef, 4> enemyDefs{ {
		//  type       baseMaxHp speed scalesWithDifficulty speedCap contactDamage fireCooldownBase
		/* Rusher    */ { 60.0f,  7.0f, true,                12.5f,   15.0f,        0.0f },
		/* Shooter   */ { 90.0f,  4.5f, false,                0.0f,    0.0f,        1.0f },
		/* Walker    */ {220.0f,  3.8f, false,                0.0f,   22.0f,        0.0f },
		/* Centipede */ {320.0f,  4.2f, false,                0.0f,   25.0f,        0.0f },
	} };
	// clang-format on
}  // namespace drk::Game::Systems
