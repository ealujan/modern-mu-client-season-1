#pragma once

#include "Tables/GameData.h"
#include "support/HudNoticeScenes.h"

#include <functional>
#include <string>
#include <vector>

// The presses on the HUD's notices and heads (chat Task 2, Step 3): frames of the HUD on a scene of its own at
// 1920 x 1080, each with what the press does before it, and the line of each. Shared by the recording
// (test_hud_notices_record) and the tests that replay it with the views drawn through their ports (chat Task 10).
namespace Client::Tests
{
// One frame of a stretch: what the press does to the scene before the frame, and what the frame must show or not.
struct PressFrame
{
    std::string note;
    std::function<void(HudScene&)> press{};
    // Substrings that must be in the frame's line, and ones that must not (each already in hex where it is a text).
    std::vector<std::string> reaches{};
    std::vector<std::string> absent{};
    // What the press left, appended to the line.
    std::function<std::string(HudScene&)> left{};
};

struct PressStretch
{
    std::string name;
    std::function<void(HudScene&)> prepare{};
    std::vector<PressFrame> frames;
};

// The frames of a stretch on a fresh scene, which `prepare` may give ports first, and the line of each.
[[nodiscard]] std::vector<std::string> PlayThePresses(const PressStretch& stretch, const Tables::GameData& data,
                                                      const HudPrepare& prepare = {});

// The right clicks on two overlapping bubbles (data/heads/presses.txt).
[[nodiscard]] PressStretch BubblePresses();
} // namespace Client::Tests
