#pragma once

#include "Render/Text/FontSet.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// Crywolf's two HUD pieces as plain data (interface step 6, family 8): what their point of the frame reads of the game,
// with its writes, for a port to show. Texts in UTF-8, as the game composes them; a look is a kind.
namespace Client::Events::Crywolf
{
enum class CrywolfLayer : std::uint8_t
{
    // HUD child 21: the results, the end's notice with the rank, and the defense's state.
    Interface,
    // HUD child 26: the altar's contract.
    Contract,
};

// One place of the results; a place without points keeps its gap.
struct CrywolfPlaceView
{
    // 0xaf + 15 · place.
    std::int32_t top = 0;
    std::string place;
    std::string name;
    std::string className;
    std::string points;
};

struct CrywolfView
{
    bool resultsShown = false;
    // 680, 681, 1973 and 1977.
    std::array<std::string, 4> headers;
    std::vector<CrywolfPlaceView> places;
    // "ganado" or "perdido", which the notice's message says, and its two lines.
    std::string result;
    std::array<std::string, 2> lines;
    // "normal", "encima" or "apretado".
    std::string resultButton;

    bool noticeShown = false;
    // The banner's art, counted from 0x6b6, its left and its alpha.
    std::int32_t banner = 0;
    float bannerLeft = 0.0f;
    float bannerAlpha = 0.0f;
    // Where the rank's art stands as it slides in; its letter, label and digits show once it arrived.
    std::int32_t rankLeft = 0;
    bool rankArrived = false;
    // The letter's art, counted from 0x6d2.
    std::int32_t rank = 0;
    // The experience's nine digits, the lowest first.
    std::array<std::int32_t, 9> digits{};

    bool defense = false;
    float decorationTop = 0.0f;
    // Each altar's kind: "" (nothing), "altar-1", "altar-2", "contratado-1", "contratado-2" or "contratado".
    std::array<std::string, 5> altars;
    // Whether BD 05 counted monsters (which icon), and the count's line.
    bool counted = false;
    std::int32_t monsters = 0;
    std::string count;
    bool bossShown = false;
    std::string boss;
    float bossWidth = 0.0f;
    float bossDu = 0.0f;
    std::int32_t minutes = 0;
    std::int32_t seconds = 0;
    // The clock and the light in the alarm's color.
    bool alarm = false;
    float lightWidth = 0.0f;
    float lightDu = 0.0f;
    // Stage 3's four lines, the first a title; empty in another stage.
    std::vector<std::string> tips;
};

struct CrywolfContractView
{
    // "pregunta" (the No and the Yes) or "aviso" (the OK).
    std::string kind;
    // The buttons' looks in the drawing's order: the No and the Yes, or the OK alone.
    std::array<std::string, 2> buttons;
    std::array<std::string, 2> lines;
    // The first line's text's number in Text.bmd (1950 + the message), which tells the window's when the text is empty.
    std::int32_t textNumber = 0;
    // The first line stands higher when there is a second.
    std::array<std::int32_t, 2> lineTops{};
    // What the piece finds and draws with: the color and the blend that an earlier piece left ("alpha", "opaque" or
    // "additive") and the font in the DC.
    std::string tint{"1 1 1 1"};
    std::string blend{"alpha"};
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
};

// Only the layer's own pointer is set.
struct CrywolfViews
{
    const CrywolfView* state = nullptr;
    const CrywolfContractView* contract = nullptr;
};

struct CrywolfPorts
{
    // False where no document shows the layer. Called only with something to show.
    std::function<bool(CrywolfLayer layer, const CrywolfViews& views)> show;
};
} // namespace Client::Events::Crywolf
