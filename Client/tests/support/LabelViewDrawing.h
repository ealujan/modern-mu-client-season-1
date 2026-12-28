#pragma once

#include "Hud/WorldLabelsView.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextStyle.h"
#include "Tooltips/FloorItemNames.h"

#include <cstdint>

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render
namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

// What the labels' views say, drawn as the game drew them before season1's documents (over the world Task 4): the
// scene tests read a view's texts, places and colors through it, and compare its quads with the recordings. The game
// draws the labels with the documents, which the gui and pixel tests compare with the same recordings.
namespace Client::Tests
{
// 0x5bbcdb: the monster's name's y, on the screen's top edge (the HudTop canvas).
inline constexpr std::int32_t MonsterNameTop = 10;

// 0x5ba790's glColor3f of a floor name's kind, as the recorded quads hold it.
[[nodiscard]] Render::Color FloorNameTint(Tooltips::FloorNameKind kind);

// The DC's colors a floor name of `kind` is drawn with: a set item's are its own (0x5bb89c's, and the set's).
[[nodiscard]] Render::Text::TextColors FloorNameColors(Tooltips::FloorNameKind kind);

// Ports that draw each view when it is shown, on the batch's canvas, and leave the batch's color white. `sprites` and
// `text` must outlive them.
[[nodiscard]] Hud::WorldLabelPorts DrawnFromTheViews(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Tests
