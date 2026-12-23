#pragma once

#include "Ui/Button.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// What the selection's windows hold for a frame, each filled at the point of the frame where the window is drawn today
// (front end Task 5): plain structs with no RmlUi type in them, texts in UTF-8 (the game's Windows-1252, decoded) and a
// button's state as a kind. The windows keep their steps, their buttons and their text fields; a document shows
// these.
namespace Client::FrontEnd
{
// The classes the create window offers, and the balloons of 0x63ce70, one per selection slot, in the pool's order
// (0x743a16c + 0x438 · i).
inline constexpr std::size_t CreatableClassCount = 5;
inline constexpr std::size_t BalloonCount = 5;

struct SelectionBarView
{
    std::int32_t left = 0, top = 0, width = 0; // LayoutSelectionBar's bar: the anchor
    Ui::ButtonView create, menu, connect, remove;
    std::string serverNotice, rightText; // +0x511 and 1710; an empty one is not drawn
    bool blocked = false;
    std::array<std::string, 2> blockedLines; // 436 and 437, placed in the design; an empty one is not drawn
};

// 0x66a050's base: the screen darkened under the create window and its preview. It holds nothing.
struct CreateBaseView
{
};

struct CreateAttribute
{
    std::string value, label; // a label that is empty is not drawn
};

struct CreateView
{
    std::int32_t left = 0, top = 0, attributesHeight = 0; // LayoutCreateWindow's box; 80, or 96 for the Dark Lord
    std::array<Ui::ButtonView, CreatableClassCount> classes;
    Ui::ButtonView ok, cancel;
    std::vector<CreateAttribute> attributes;
    std::vector<std::string> description;
    std::string name;
    // Where the name EDIT's text goes in 640 × 480 (LayoutCreateWindow's nameField), and DesignX of the name's measured
    // width, which the caret adds to it: the measure is the game's, so the document takes them as data.
    std::int32_t nameLeft = 0, nameTop = 0;
    std::int32_t nameColumns = 0;
};

// 0x63cc60's tests of the CtlCode, in their order: they pick the name's colour.
enum class BalloonNameKind : std::uint8_t
{
    Ctl01,
    Ctl12,
    Ctl04,
    Ctl08Or20,
    Plain
};

struct BalloonView
{
    bool shown = false;
    std::int32_t boxLeft = 0, boxTop = 0; // where the last draw left the box (0, 0 at first)
    std::int32_t left = 0, top = 0;       // the new place, from the projection
    std::string name;
    BalloonNameKind nameKind{};
    std::string guild, classAndLevel;
    bool extraLines = false;
    std::array<std::string, 3> extra; // 1241 to 1243, with CtlCode & 0x80
};

struct BalloonsView
{
    std::array<BalloonView, BalloonCount> balloons;
    // Why the draw stopped (0x63ca76), if it did: the balloons before the cut are whole and the one it stopped at has
    // only its box, shown with no texts.
    std::optional<std::string> cut;
};
} // namespace Client::FrontEnd
