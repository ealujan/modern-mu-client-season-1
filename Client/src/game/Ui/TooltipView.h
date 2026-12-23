#pragma once

#include "Render/CanvasTransform.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The box of a tooltip or of a help (0x5af090) as a view (interface step 6, family 6): Tooltips::FillTheTooltip
// measures and places it from the game's lines, and a season1 document or the ported drawing draws it.
namespace Client::Ui
{
// Which piece fills the box. The documents read the word: objeto, reparar, mascota, habilidad, orden, estado, conjunto,
// cartel, teclas, ayuda-objeto and retrato.
enum class TooltipSource : std::uint8_t
{
    Item,
    Repair,
    Pet,
    Skill,
    Order,
    Status,
    SetWindow,
    SetLabel,
    FunctionHelp,
    ItemHelp,
    Portrait,
};

// The eleven colours of 0x5af368 by what they mean, in its order: normal, opcion, falta, dorado, excelente, aviso,
// arcangel, nota, tu-fila, conjunto and apagado.
enum class TooltipKind : std::uint8_t
{
    Normal,
    Option,
    Missing,
    Gold,
    Excellent,
    Warning,
    Archangel,
    Note,
    HeroRow,
    SetPiece,
    Off,
};

struct TooltipLineView
{
    std::string text; // UTF-8
    TooltipKind kind{};
    bool bold = false;
    std::int32_t left = 0, top = 0;            // 640 × 480 units, whole, as 0x5af090 truncates them
    std::int32_t firstColumn = 0, columns = 0; // the area's pixels, ITextDrawer::DrawColumns' own numbers
    // Half rows above it: 1 for each "\n", 2 for each " ". Those after the last drawn line are in no line's gap, only
    // in the view's `height`.
    std::int32_t gap = 0;

    friend bool operator==(const TooltipLineView&, const TooltipLineView&) = default;
};

// What the box hangs from: its middle, and the item's top and bottom (equal without an item).
struct TooltipAnchor
{
    std::int32_t x = 0, top = 0, bottom = 0;

    friend bool operator==(const TooltipAnchor&, const TooltipAnchor&) = default;
};

struct TooltipView
{
    TooltipSource source{};
    bool framed = true;
    std::int32_t left = 0, top = 0;
    float width = 0.0f, height = 0.0f; // exact
    TooltipAnchor anchor{};
    std::vector<TooltipLineView> lines{}; // the drawn ones: a "\n" or a " " is the next line's gap
    std::vector<TooltipLineView> cells{}; // the item help's columns, drawn after the lines, without a frame

    friend bool operator==(const TooltipView&, const TooltipView&) = default;
};

struct TooltipPorts
{
    // The view's document shown and drawn now on `canvas`; false if it has none open.
    std::function<bool(const TooltipView& view, const Render::CanvasTransform& canvas)> show;
};
} // namespace Client::Ui
