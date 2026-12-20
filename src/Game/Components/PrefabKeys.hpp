#pragma once

namespace drk::Game::PrefabKeys {
	// Well-known PrefabRegistry keys that gameplay code (LevelSerializer,
	// EnemySystem/PickupSystem wiring...) special-cases by identity, not just
	// by visual construction. Most prefab kinds never need an entry here -
	// only the ones something outside PrefabFactory reads meaning from.
	constexpr const char *Floor = "Floor";
	constexpr const char *Wall = "Wall";
	constexpr const char *Pillar = "Pillar";
	constexpr const char *PlayerSpawn = "PlayerSpawn";
	constexpr const char *EnemySpawner = "EnemySpawner";
	constexpr const char *HealthPickup = "HealthPickup";
	constexpr const char *PointLight = "PointLight";
}  // namespace drk::Game::PrefabKeys
