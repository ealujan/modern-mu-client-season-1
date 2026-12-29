#pragma once

#include "Render/BlendMode.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The castle battle's HUD pieces as plain data (interface step 6, family 8): what their point of the
// frame reads of the game, with its writes, for a port to show. Texts in UTF-8, as the game composes them; a look is a
// kind.
namespace Client::CastleSiege
{
enum class SiegeLayer : std::uint8_t
{
    Weapon,
    Gate,
    Skill,
    SkillHelp,
    Clock,
    Panel,
    SwitchHolders,
};

struct SiegeChoiceView
{
    std::string label;
    // "normal", "encima" or "elegida".
    std::string kind;
};

struct SiegeWeaponView
{
    // 0: nothing. 1: three small and a big; 2: two and a big; another: no title and no choices.
    std::int32_t mode = 0;
    std::string title;
    // 1409 to 1411.
    std::array<std::string, 3> notes;
    // The big one last.
    std::vector<SiegeChoiceView> choices;
    std::string action;
    bool actionOn = false;
    Ui::HelpView closeHelp;
    // What the DC holds for the notes, the labels and an action that is off: the title's bold and gray, or what an
    // earlier piece left when the mode has no title.
    Render::Text::FontKind font = Render::Text::FontKind::Normal;
    Render::PackedColor textColor{};
    Render::PackedColor background{};
    // The blend the window finds and draws with until its first choice: "opaque" as the windows start, "alpha" after a
    // party's list.
    std::string blend{"opaque"};
};

struct SiegeGateView
{
    bool shown = false;
    std::string title;
    // 1476 to 1478, the last over 0xff0000a0.
    std::array<std::string, 3> notes;
    bool opened = false;
    bool lit = false;
    std::string action;
    Ui::HelpView closeHelp;
};

struct SiegeSkillView
{
    bool shown = false;
    bool enough = false;
    float iconU = 0;
    float iconV = 0;
    // The skill counted from 57: its cell in an atlas of 8 columns.
    std::int32_t iconCell = 0;
    std::int32_t points = 0;
    std::int32_t cost = 0;
    // "normal" or "apretada".
    std::string up;
    std::string down;
    // 1474, its own layer.
    Ui::HelpView help;
};

struct SiegeClockView
{
    bool shown = false;
    bool dot = false;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t hours = 0;
    std::int32_t minutes = 0;
};

struct SwitchHoldersView
{
    // Each at its own top.
    std::array<Ui::HelpView, 2> lines;
};

// Its places are from the map's corner, which stands at (23, 45) of the panel.
struct SiegeDotView
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    // 3 x 3: "neutral", "amigo", "enemigo", "npc", "heroe", "miembro", "miembro-1", "miembro-2", or "miembro-sin-color"
    // for the white at the panel's alpha of a member before any of the three.
    std::string kind;
};

// A mark on the map, or the one in the hand: its number at (-10, -6) of its point and its art at (-8, -8). A mark on
// the map is opaque with its flash's tint; the one in the hand is white at the panel's alpha, without a flash.
struct SiegeMarkView
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t number = 0;
    // The art 0x6a0 to 0x6a2 by 0 to 2; a mark of the server can say more.
    std::int32_t order = 0;
    float width = 0;
    float height = 0;
    float du = 0;
    float dv = 0;
    float digitHeight = 8;
    // The green and blue of its tint.
    float flash = 1;
};

struct SiegeOrderRowView
{
    std::int32_t number = 0;
    bool chosen = false;
    // The highlight of the chosen one.
    float du = 0;
    float dv = 0;
    float width = 0;
    float height = 0;
};

struct SiegePanelView
{
    bool shown = false;
    std::int32_t x = 0;
    std::int32_t y = 0;
    std::int32_t zoom = 1;
    float alpha = 1;
    // The blend the map is drawn with: the main bar's numbers' (0x620a00 in 0x5a9630), which the keypad between them
    // does not change.
    std::string blend{"alpha"};
    std::int32_t percent = 100;
    // The map's crop.
    float u = 0;
    float v = 0;
    float du = 0;
    float dv = 0;
    // The actors in their order, then the hero.
    std::vector<SiegeDotView> dots;
    // The hero's dot, and where the hero looks: degrees counterclockwise from the map's top, from 0 to 359.
    std::int32_t heroLeft = 0;
    std::int32_t heroTop = 0;
    std::int32_t heroTurn = 0;
    std::vector<SiegeDotView> members;
    std::vector<SiegeMarkView> marks;
    std::optional<SiegeMarkView> inHand;
    // The commander's panel, of a master without union or whose guild leads its union: its seven rows.
    bool commander = false;
    std::array<SiegeOrderRowView, 7> rows;
    bool menuShown = false;
    // From the panel's top.
    std::int32_t menuTop = 0;
    std::array<bool, 3> menuLit{};
};

// Only the layer's own pointer is set.
struct SiegeViews
{
    const SiegeWeaponView* weapon = nullptr;
    const SiegeGateView* gate = nullptr;
    const SiegeSkillView* skill = nullptr;
    const SiegeClockView* clock = nullptr;
    const SiegePanelView* panel = nullptr;
    const SwitchHoldersView* holders = nullptr;
};

struct SiegePorts
{
    // False where no document shows the layer.
    std::function<bool(SiegeLayer layer, const SiegeViews& views)> show;
};

// The blend's word in the documents: "opaque", "alpha" or "additive".
[[nodiscard]] std::string BlendKindOf(Render::BlendMode blend);
} // namespace Client::CastleSiege
