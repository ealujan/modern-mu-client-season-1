#pragma once

#include "Render/PackedColor.h"
#include "Ui/KitColors.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// The duel's score and request as plain data (interface step 6, social Task 2): what the HUD's stage 14 and the scene's
// 2D pass read of the game, in their order and with their rand(), for the duel's documents to show.
namespace Client::Social
{
// 0x6c8e5c of each text of the duel: the fills leave the last in the DC, and the documents draw each text in the colors
// their RML names (the same ones).
namespace DuelText
{
inline constexpr Render::PackedColor Shadow = Ui::KitColors::Black;
inline constexpr Render::PackedColor Hero = Ui::KitColors::Azure;
inline constexpr Render::PackedColor Versus = Ui::KitColors::Orange;
inline constexpr Render::PackedColor Rival{0xff1919ffu};
inline constexpr Render::PackedColor RequestName{0xff18cfffu};
inline constexpr Render::PackedColor Request{0xffdcdcdcu};
} // namespace DuelText

struct DuelScoreView
{
    bool shown = false;
    // The first of the eight world-width calls, half with CDQ and SAR, as the original's float.
    float center = 0.0f;
    std::string heroName;
    std::string rivalName;
    std::int32_t heroScore = 0;
    std::int32_t rivalScore = 0;
};

struct DuelRequestView
{
    bool shown = false;
    // "[name]".
    std::string name;
    // Text.bmd 910 and 911.
    std::array<std::string, 2> lines;
    bool yesHovered = false;
    bool noHovered = false;
};

struct DuelView
{
    DuelScoreView score;
    DuelRequestView request;
};

enum class DuelLayer : std::uint8_t
{
    // 14: duelo-marcador.rml
    Score,
    // The duel request's stage: duelo.rml
    Request,
};

// What the HUD and the step ask of the duel's documents. Without them, the request's rectangles are today's.
struct DuelPorts
{
    // The request's zones: "duelo" (the box), "si" and "no".
    std::function<bool(std::string_view zone)> inZone;
    std::function<void(DuelLayer layer, const DuelView& view)> show;
};
} // namespace Client::Social
