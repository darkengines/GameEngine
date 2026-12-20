#pragma once
#define GLM_ENABLE_EXPERIMENTAL

#include <entt/entt.hpp>
#include <vulkan/vulkan.hpp>

#include "../../Editors/DecalFactory.hpp"
#include "../../Editors/MaterialLibrary.hpp"
#include "../../Game/Applications/GameApplication.hpp"
#include "../Behaviors/CentipedeBehaviorSystem.hpp"
#include "../Behaviors/PickupBehaviorSystem.hpp"
#include "../Behaviors/PlayerBehaviorSystem.hpp"
#include "../Behaviors/RusherBehaviorSystem.hpp"
#include "../Behaviors/ShooterBehaviorSystem.hpp"
#include "../Behaviors/WalkerBehaviorSystem.hpp"
#include "../Behaviors/WaveBehaviorSystem.hpp"
#include "../Controllers/GameInputController.hpp"
#include "../../Game/Prefabs/PrefabFactory.hpp"
#include "../../Game/Renderers/HudRenderer.hpp"
#include "../Systems/EnemySystem.hpp"
#include "../Systems/HudSystem.hpp"
#include "../Systems/PickupSystem.hpp"
#include "../Systems/PlayerSystem.hpp"
#include "../Systems/RunnerSystem.hpp"
#include "../Systems/WaveSystem.hpp"

#include <optional>
#include <string>

namespace drk::Game::Applications {
	// The doomlike: wave-survival FPS built on the engine's GameApplication
	// loop. Everything here is game-specific; the frame loop, system graph
	// and swapchain plumbing live in Game/Applications/GameApplication.
	class Game : public GameApplication {
		public:
			explicit Game(EngineServices &services);
			void setLevelPath(std::optional<std::string> path) { levelPath = std::move(path); }
			void setRunnerMode(bool enabled) { runnerMode = enabled; }

		protected:
			void onStart() override;
			void onFrame(float frameTime) override;
			void onFixedUpdate(float fixedDeltaTime) override;
			void onPhysicsStepped(int subSteps) override;
			void onLateFrame(float frameTime, float interpolationAlpha) override;
			void onWarmUpStorages(entt::registry &registry) override;
			void onSystemsUpdated() override;
			std::span<const Renderers::HudElement> onBuildHud(vk::Extent2D extent) override;

			bool pendingJump = false;
			bool pendingDash = false;
			bool pendingFire = false;
			int pendingWeaponSelect = -1;
			Controllers::InputSnapshot fixedInput;
			Controllers::GameInputController inputController;
			Prefabs::PrefabFactory prefabFactory;
			// Lets a level JSON's optional "materialDirectory"/"decals"
			// entries (see LevelSerializer.hpp) actually show up in real
			// gameplay - drkgame only ever loads the flat level format, never
			// the editor's Scenes directory format.
			drk::Editors::MaterialLibrary materialLibrary;
			drk::Editors::DecalFactory decalFactory;
			drk::Game::Systems::PlayerSystem playerSystem;
			drk::Game::Systems::EnemySystem enemySystem;
			drk::Game::Systems::WaveSystem waveSystem;
			drk::Game::Systems::RunnerSystem runnerSystem;
			drk::Game::Systems::HudSystem hudSystem;
			drk::Game::Systems::PickupSystem pickupSystem;
			// Wrap the systems above behind the uniform IBehaviorSystem
			// contract (see Behaviors/IBehaviorSystem.hpp) - declared after
			// the systems they reference since member init order follows
			// declaration order. Called by name in Game::run()'s fixed-step
			// lambda (not yet iterated as a single generic list: player
			// always runs, enemies+wave are runnerMode-gated, and the
			// enemy behaviors must sandwich EnemySystem::update() - the
			// ordering doesn't fit one flat loop yet).
			Behaviors::PlayerBehaviorSystem playerBehaviorSystem;
			Behaviors::RusherBehaviorSystem rusherBehaviorSystem;
			Behaviors::ShooterBehaviorSystem shooterBehaviorSystem;
			Behaviors::WalkerBehaviorSystem walkerBehaviorSystem;
			Behaviors::CentipedeBehaviorSystem centipedeBehaviorSystem;
			Behaviors::WaveBehaviorSystem waveBehaviorSystem;
			Behaviors::PickupBehaviorSystem pickupBehaviorSystem;
			std::optional<std::string> levelPath;
			bool runnerMode = false;
			float hudRefreshLeft = 0.0f;

	};
}  // namespace drk::Game::Applications
