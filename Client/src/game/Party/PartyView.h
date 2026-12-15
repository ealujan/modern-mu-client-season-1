#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The party's three drawings as plain data (interface step 6, social Task 2): what the HUD's stages 3 and 18 read of
// the game, in their order and with their rand(), for the party's documents to show. Texts in UTF-8, as the game
// composes them; a bar's colour is a kind.
namespace Client::Party
{
// 0x6c8e5c and 0x6c8e64 of each text of the party: the fills leave them in the DC, and the documents draw each text in
// the colors their RML names (the same ones).
namespace PartyText
{
inline constexpr Render::Text::TextColors Title{.text = Render::PackedColor{0xffdcdcdcu},
                                                .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::Text::TextColors Line{.text = Render::PackedColor{0xffe6e6e6u}};
inline constexpr Render::Text::TextColors Closed{.text = Render::PackedColor{0xffffffffu}};
inline constexpr Render::Text::TextColors Leader{.text = Render::PackedColor{0xffffffffu},
                                                 .background = Render::PackedColor{0xff962828u}};
inline constexpr Render::Text::TextColors Member{.text = Render::PackedColor{0xffffe6d2u}};
inline constexpr Render::Text::TextColors MemberData{.text = Render::PackedColor{0xffd2e6ffu}};
inline constexpr Render::Text::TextColors KickHelp{.text = Render::PackedColor{0xffffffffu},
                                                   .background = Render::PackedColor{0xff000000u}};
} // namespace PartyText

struct PartyHelp
{
    bool shown = false;
    std::string text;
};

// 0x5f0df0, one every 35.
struct PartyMember
{
    std::string name;
    std::string map;
    // "x,y".
    std::string cell;
    // "( life / maxLife )".
    std::string numbers;
    // The first, on the red background: "lider".
    bool leader = false;
    // The life bar's width of 90, as the original's float (the lesser of life and maximum over the maximum).
    float life = 0.0f;
    // The hero is the leader or this member: the kick button is drawn.
    bool kickShown = false;
    // With the mouse over it and the left button down: exit_02.jpg.
    bool kickPressed = false;
    // Filled once the window has its place (the hover depends on where it stands this frame).
    PartyHelp kickHelp;
};

// 0x5f130a, one every 19 from the world's width - 50.
struct PartyListRow
{
    // Exact: the original's floats.
    float left = 0.0f;
    float top = 0.0f;
    // A member in the viewport has its background; the mouse over it lights it.
    bool backShown = true;
    bool hovered = false;
    int tenths = 0;
    // "normal", "lejos" (not in the viewport) or "marcado" (+0x20 & 8).
    std::string mark;
    std::string name;
};

// 0x5a89b0, over a head, from the projection.
struct PartyLifeBar
{
    float left = 0.0f;
    float top = 0.0f;
    int tenths = 0;
    bool hovered = false;
    // "HP : n0%", with the mouse over the bar.
    std::string text;
};

struct PartyView
{
    // 3: with members (a count over 0), even if none has a character.
    bool lifeShown = false;
    std::vector<PartyLifeBar> life;
    // The DC's font and colours the bars' text goes out in (0x465950 with mode 1, whatever is set).
    Render::Text::FontKind lifeFont = Render::Text::FontKind::Normal;
    Render::Text::TextColors lifeColors{};
    // 18, open
    bool open = false;
    std::string title;
    // 191..197, with no members.
    bool emptyParty = false;
    std::array<std::string, 7> emptyLines;
    std::vector<PartyMember> members;
    PartyHelp closeHelp;
    // 18, closed: the rows, with the list's left, where its bottom edge goes and the sides' height (the original's
    // floats; a count under 0 draws no rows and negative sides).
    bool listShown = false;
    float listLeft = 0.0f;
    float listEnd = 0.0f;
    float listSides = 0.0f;
    std::vector<PartyListRow> list;
};

enum class PartyLayer : std::uint8_t
{
    // 3: grupo-vida.rml
    Life,
    // 18, open: grupo.rml
    Window,
    // 18, closed: grupo-lista.rml
    List,
};

struct PartyPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    Kernel::PartyLayout layout;
};

// What the HUD asks of the party's documents. Without them (nullptr in PartyWindowState, or no place), the corner is
// today's (0x1c2, 0) and the layout the default.
struct PartyPorts
{
    // The window laid out with `view` (no helps yet): its corner and its places.
    std::function<std::optional<PartyPlace>(const PartyView& view)> place;
    // The layer's part of the view, at its point of the frame.
    std::function<void(PartyLayer layer, const PartyView& view)> show;
};

// In Session::RuntimeStates::partyWindow; PartyPanels and the HUD (ModuleStates::partyWindow) hold it.
struct PartyWindowState
{
    const PartyPorts* ports = nullptr;
};
} // namespace Client::Party
