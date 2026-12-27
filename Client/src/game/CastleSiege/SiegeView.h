#pragma once

#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The castle battle's HUD pieces but its minimap as plain data (interface step 6, family 8): what their point of the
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

struct SiegePanelView;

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
    std::function<void(SiegeLayer layer, const SiegeViews& views)> show;
};
} // namespace Client::CastleSiege
