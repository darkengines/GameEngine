#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <array>
#include <cstddef>

namespace drk::Game::Systems {
	// Projectile pools by caliber; every weapon fires from one of these.
	enum ProjectilePoolIndex : size_t {
		PelletPool = 0,   // shotgun pellets, minigun rounds, submunitions
		SniperPool,       // fast piercing rounds
		CanonPool,        // heavy ball
		GrenadePool,      // bouncing fused grenades
		RocketPool,       // impact-detonated rockets
		ProjectilePoolCount,
	};

	struct WeaponDef {
		const char *name;
		float cooldown;
		int pellets;
		float spread;           // radians, max deviation
		float speed;
		float damage;           // direct hit damage per pellet
		int pierceCount;        // enemies pierced before stopping
		float pierceFalloff;    // damage multiplier after each pierce
		float explosionRadius;  // 0 = no explosion
		float explosionDamage;
		float fuseTime;         // seconds; 0 = no fuse
		int submunitions;       // pellets spawned by the explosion
		bool explodeOnStop;     // detonate when the body loses its speed (impact)
		size_t poolIndex;
	};

	// clang-format off
	inline constexpr std::array<WeaponDef, 6> weaponDefs{ {
		//  name        cooldown pellets spread  speed damage pierce falloff explRad explDmg fuse submun stop  pool
		{ "Shotgun",       0.90f,  8,    0.10f,  35.f,  14.f,   0,    0.5f,    0.f,    0.f, 0.f,  0, false, PelletPool },
		{ "Minigun",       0.07f,  1,    0.035f, 45.f,   7.f,   0,    0.5f,    0.f,    0.f, 0.f,  0, false, PelletPool },
		{ "Sniper",        1.20f,  1,    0.0f,   90.f,  90.f,   1,    0.5f,    0.f,    0.f, 0.f,  0, false, SniperPool },
		{ "Canon",         1.10f,  1,    0.0f,   26.f,  85.f,   0,    0.5f,    0.f,    0.f, 0.f,  0, false, CanonPool },
		{ "Grenade",       0.90f,  1,    0.0f,   20.f,  30.f,   0,    0.5f,    4.0f,  60.f, 2.f,  6, false, GrenadePool },
		{ "Rocket",        1.20f,  1,    0.0f,   30.f,  40.f,   0,    0.5f,    3.5f,  70.f, 0.f,  0, true,  RocketPool },
	} };
	// clang-format on
}  // namespace drk::Game::Systems
