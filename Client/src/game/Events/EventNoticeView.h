#pragma once

#include "Render/PackedColor.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The event notices as plain data (interface step 6, family 8): what their point of the frame reads of the game, with
// its writes, for a port to show. Texts in UTF-8, as the game composes them; a look is a kind.
namespace Client::Events
{
enum class NoticeLayer : std::uint8_t
{
    // The event object's countdown (stage 11), on the Left canvas.
    Countdown,
    // Blood and Chaos Castle's points and time (stage 11).
    CastlePoints,
    // The event time and the war's outcome, after the HUD.
    EventTime,
};

struct CountdownView
{
    std::string text;
};

struct CastlePointsView
{
    // Empty without a kill target: the title and the time then stand a row higher.
    std::string points;
    std::string title;
    std::int32_t titleTop = 0;
    std::string time;
    std::int32_t timeTop = 0;
    // "normal", or "poco" under five minutes.
    std::string timeKind;
};

// One side or the draw's line of the war's verdict.
struct VerdictView
{
    std::string text;
    std::int32_t left = 0;
    // "empate", "primero" or "segundo": the left and the right side of a war that one guild won.
    std::string kind;
};

struct EventTimeView
{
    // Empty without a time to show. It stands centred on `center`, and its shadow one unit right and down.
    std::string time;
    std::int32_t center = 0;
    // "normal", or "ultimo" in the last minute.
    std::string timeKind;
    // What the time and the outcome's frame are drawn with: the main bar's numbers' blend, the last one that the HUD
    // sets (0x620a00 in 0x5a9630), and the colour of the last piece that the HUD drew.
    std::string blend{"alpha"};
    std::string tint{"1 1 1 1"};
    bool outcomeShown = false;
    // What the DC holds behind the outcome's texts.
    Render::PackedColor background{};
    std::string title;
    std::string versus;
    std::array<std::string, 2> names;
    std::array<std::int32_t, 2> nameLefts{};
    std::array<std::string, 2> scores;
    std::vector<VerdictView> verdict;
    bool okLit = false;
};

// Only the layer's own pointer is set.
struct NoticeViews
{
    const CountdownView* countdown = nullptr;
    const CastlePointsView* points = nullptr;
    const EventTimeView* time = nullptr;
};

struct NoticePorts
{
    std::function<void(NoticeLayer, const NoticeViews&)> show;
};
} // namespace Client::Events
