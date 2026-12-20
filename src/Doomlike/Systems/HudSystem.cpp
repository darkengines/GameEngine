#include "HudSystem.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

#include "../Components/Health.hpp"
#include "../Components/Player.hpp"

namespace drk::Game::Systems {
	namespace {
		// One chip color per weapon, matching the projectile colors.
		constexpr std::array<glm::vec4, 6> weaponChipColors{ {
			{ 1.0f, 0.85f, 0.2f, 1.0f },   // shotgun - pellets
			{ 1.0f, 0.65f, 0.15f, 1.0f },  // minigun
			{ 0.3f, 0.9f, 1.0f, 1.0f },    // sniper
			{ 0.55f, 0.5f, 0.5f, 1.0f },   // canon
			{ 0.3f, 0.9f, 0.3f, 1.0f },    // grenade
			{ 1.0f, 0.35f, 0.1f, 1.0f },   // rocket
		} };

		constexpr float marginPx = 28.0f;
		constexpr float barWidthPx = 280.0f;
		constexpr float barHeightPx = 14.0f;
		constexpr float borderPx = 3.0f;
		constexpr float chipSizePx = 20.0f;
		constexpr float crosshairRadiusPx = 3.5f;

		// 3x5 pixel-block digits (row 0 = top, bit 2 = left column), used to
		// draw numbers as small quads since drkgame has no font renderer.
		constexpr std::array<std::array<uint8_t, 5>, 10> digitGlyphs{ { { { 0b111, 0b101, 0b101, 0b101, 0b111 } },
			{ { 0b010, 0b110, 0b010, 0b010, 0b111 } },
			{ { 0b111, 0b001, 0b111, 0b100, 0b111 } },
			{ { 0b111, 0b001, 0b111, 0b001, 0b111 } },
			{ { 0b101, 0b101, 0b111, 0b001, 0b001 } },
			{ { 0b111, 0b100, 0b111, 0b001, 0b111 } },
			{ { 0b111, 0b100, 0b111, 0b101, 0b111 } },
			{ { 0b111, 0b001, 0b001, 0b001, 0b001 } },
			{ { 0b111, 0b101, 0b111, 0b101, 0b111 } },
			{ { 0b111, 0b101, 0b111, 0b001, 0b111 } } } };

		constexpr float statsCellPx = 3.0f;
		constexpr float statsCellGapPx = 1.0f;
		constexpr float statsGlyphWidthPx = 3.0f * statsCellPx + 2.0f * statsCellGapPx;
		constexpr float statsGlyphHeightPx = 5.0f * statsCellPx + 4.0f * statsCellGapPx;
		constexpr float statsDigitSpacingPx = statsCellPx;
		constexpr float statsRowSpacingPx = 6.0f;
		constexpr float statsSwatchSizePx = statsGlyphHeightPx;
		constexpr float statsSwatchGapPx = 6.0f;
		constexpr float statsMarginPx = 16.0f;
	}  // namespace

	HudSystem::HudSystem(entt::registry &registry, PlayerSystem &playerSystem, Graphics::Systems::GpuStatsSystem &gpuStatsSystem)
		: registry(registry), playerSystem(playerSystem), gpuStatsSystem(gpuStatsSystem) {}

	const std::vector<Renderers::HudElement> &HudSystem::buildElements(vk::Extent2D extent) {
		elements.clear();
		const auto width = static_cast<float>(extent.width);
		const auto height = static_cast<float>(extent.height);
		appendGpuStats(width, height);
		if (playerSystem.getPlayerEntity() == entt::null)
			return elements;

		// Pixel rect (x,y from bottom-left of the screen) to NDC (y down).
		const auto rect = [&](float leftPx, float bottomPx, float widthPx, float heightPx) {
			return std::pair<glm::vec2, glm::vec2>{
				{ (leftPx + widthPx * 0.5f) / width * 2.0f - 1.0f,
					1.0f - (bottomPx + heightPx * 0.5f) / height * 2.0f },
				{ widthPx / width, heightPx / height },
			};
		};

		// Crosshair: anti-aliased disc at screen center.
		elements.push_back({ { 0.0f, 0.0f },
			{ crosshairRadiusPx * 2.0f / width, crosshairRadiusPx * 2.0f / height },
			{ 1.0f, 1.0f, 1.0f, 0.9f },
			1.0f });

		const auto &health = registry.get<Components::Health>(playerSystem.getPlayerEntity());
		const float ratio = std::clamp(health.current / health.max, 0.0f, 1.0f);

		// Health bar background (bottom-left).
		const auto [backgroundCenter, backgroundHalfSize] = rect(marginPx,
			marginPx,
			barWidthPx + 2.0f * borderPx,
			barHeightPx + 2.0f * borderPx);
		elements.push_back({ backgroundCenter, backgroundHalfSize, { 0.02f, 0.02f, 0.02f, 0.6f }, 0.0f });

		// Left-anchored fill, green/yellow/red by remaining health.
		const auto fillColor = ratio > 0.6f ? glm::vec4(0.25f, 0.9f, 0.3f, 0.95f)
			: ratio > 0.3f ? glm::vec4(0.95f, 0.85f, 0.2f, 0.95f)
						   : glm::vec4(0.95f, 0.2f, 0.15f, 0.95f);
		const auto [fillCenter, fillHalfSize] = rect(marginPx + borderPx,
			marginPx + borderPx,
			std::max(barWidthPx * ratio, 1.0f),
			barHeightPx);
		elements.push_back({ fillCenter, fillHalfSize, fillColor, 0.0f });

		// Weapon chip to the right of the bar.
		const auto &player = registry.get<Components::Player>(playerSystem.getPlayerEntity());
		const auto [chipCenter, chipHalfSize] = rect(marginPx + barWidthPx + 2.0f * borderPx + 12.0f,
			marginPx,
			chipSizePx,
			chipSizePx);
		elements.push_back({ chipCenter, chipHalfSize, weaponChipColors[player.currentWeapon], 0.0f });

		return elements;
	}

	// Six rows, top-right corner: a color swatch (label) followed by the
	// value drawn digit-by-digit in the tiny bitmap font above. See
	// GpuStatsSystem for exactly what each count tracks - the goal is making
	// a leak visible (a count that keeps climbing after a wave reset or level
	// reload) rather than a polished readout.
	void HudSystem::appendGpuStats(float width, float height) {
		const auto rect = [&](float leftPx, float bottomPx, float widthPx, float heightPx) {
			return std::pair<glm::vec2, glm::vec2>{
				{ (leftPx + widthPx * 0.5f) / width * 2.0f - 1.0f,
					1.0f - (bottomPx + heightPx * 0.5f) / height * 2.0f },
				{ widthPx / width, heightPx / height },
			};
		};

		const auto &stats = gpuStatsSystem.getStats();
		const std::array<std::pair<glm::vec4, uint32_t>, 6> statRows{ {
			{ { 0.3f, 0.9f, 0.3f, 1.0f }, static_cast<uint32_t>(stats.fps + 0.5f) },
			{ { 0.95f, 0.85f, 0.2f, 1.0f }, static_cast<uint32_t>(stats.vramUsedBytes / (1024ull * 1024ull)) },
			{ { 0.9f, 0.5f, 0.2f, 1.0f }, stats.vertexIndexBufferCount },
			{ { 0.3f, 0.75f, 1.0f, 1.0f }, stats.textureCount },
			{ { 0.75f, 0.4f, 0.9f, 1.0f }, stats.objectBufferCount },
			{ { 0.95f, 0.95f, 0.95f, 1.0f }, stats.meshInstanceCount },
		} };

		float rowTopPx = statsMarginPx;
		for (const auto &[color, value] : statRows) {
			const auto [swatchCenter, swatchHalfSize] = rect(width - statsMarginPx - statsSwatchSizePx,
				height - rowTopPx - statsSwatchSizePx,
				statsSwatchSizePx,
				statsSwatchSizePx);
			elements.push_back({ swatchCenter, swatchHalfSize, color, 0.0f });

			const std::string digits = std::to_string(value);
			float digitRightPx = width - statsMarginPx - statsSwatchSizePx - statsSwatchGapPx;
			for (auto digitIt = digits.rbegin(); digitIt != digits.rend(); ++digitIt) {
				const auto &glyph = digitGlyphs[*digitIt - '0'];
				const float glyphLeftPx = digitRightPx - statsGlyphWidthPx;
				for (int glyphRow = 0; glyphRow < 5; glyphRow++) {
					for (int column = 0; column < 3; column++) {
						if (((glyph[glyphRow] >> (2 - column)) & 1u) == 0u)
							continue;
						const float cellLeftPx = glyphLeftPx + static_cast<float>(column) * (statsCellPx + statsCellGapPx);
						const float cellTopPx = rowTopPx + static_cast<float>(glyphRow) * (statsCellPx + statsCellGapPx);
						const auto [cellCenter, cellHalfSize] =
							rect(cellLeftPx, height - cellTopPx - statsCellPx, statsCellPx, statsCellPx);
						elements.push_back({ cellCenter, cellHalfSize, color, 0.0f });
					}
				}
				digitRightPx = glyphLeftPx - statsDigitSpacingPx;
			}
			rowTopPx += statsGlyphHeightPx + statsRowSpacingPx;
		}
	}
}  // namespace drk::Game::Systems
