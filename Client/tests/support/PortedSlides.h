#pragma once

#include "Ui/SlidesView.h"
#include "support/HudNoticeScenes.h"

#include <span>

// The banner's ported drawing, deleted from the game when season1's document took its place (chat Task 9), for the
// states that data/hud-notices/ does not hold: a text wider than the screen, scrolled until both ends are clipped.
namespace Client::Tests
{
// 0x46a540's drawing of `view`, into the scene's batch and text.
void DrawThePortedSlides(const Ui::SlidesView& view, HudScene& scene);

// A normal and a bold banner wider than 1920, clipped at both ends at both sizes.
[[nodiscard]] std::span<const HudState> LongBannerStates();
} // namespace Client::Tests
