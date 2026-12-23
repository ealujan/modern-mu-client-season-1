#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/TooltipView.h"

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The tooltips' and helps' season1 documents (interface step 6, family 6): four documents over one template
// (caja-ayuda.rml), each with its own model, so that two boxes of a frame do not rebuild each other's. They take no
// input and have no zones.
namespace Client::GameGui
{
enum class TooltipDocument : std::uint8_t
{
    Item,
    Skill,
    Set,
    Helps,
};
inline constexpr std::array<std::string_view, 4> TooltipDocuments{"ayuda-objeto", "ayuda-habilidad", "ayuda-conjunto",
                                                                  "ayudas"};
inline constexpr std::array<std::string_view, 4> TooltipModelNames{"itemTooltip", "skillTooltip", "setTooltip",
                                                                   "helps"};
// What the models' documents must know that no field says (contracts.md).
inline constexpr std::string_view TooltipContractNotes =
    "The box of a tooltip or of a help, as the game measured and placed it, in reference units of the canvas it is "
    "drawn on. `source` says which piece filled it: objeto (an item's, and the sale's warning), reparar (the repair "
    "mode's), mascota (the horse's or the raven's), habilidad (a skill's), orden (a raven's order), estado (a status "
    "icon's help), conjunto (the set window), cartel (the set's label), teclas (F1's helps), ayuda-objeto (F1's item "
    "help) and retrato (the letter portrait's help). `framed` says whether the box has its frame and background. "
    "`left`, `top`, `width` and `height` are the box's; `anchorX`, `anchorTop` and `anchorBottom` are what it hangs "
    "from (its middle and the item's top and bottom), which season1 does not read. Each item of `lines` is a drawn "
    "line: its `text`, its `kind`, `bold`, its `left` and `top`, its `columns` as mu-text reads them and its `gap`, "
    "the half rows the game left above it (the ones after the last line are only in `height`), which season1 does not "
    "read. The kinds, one per color of the original: normal (white), opcion (light blue: options, bonuses, a skill's "
    "name, a help's title), falta (red: a requirement not met, no trade, not enough zen, ten million or more), dorado "
    "(gold: +7 or more, jewels, quest items, a set's title, a million or more), excelente (green: an excellent item, "
    "a hundred thousand or more), aviso (white on dark red: a warning, or a class it is not for), arcangel (magenta: "
    "the Archangel's weapons), nota (white on dark blue: how to use it), tu-fila (white on ochre: the hero's or the "
    "item's row in a table of levels), conjunto (green on blue: the name of a set's piece) and apagado (grey: a set "
    "option that is not active). `cells`, in `helps` alone, are the item help's columns, drawn after the lines.";

[[nodiscard]] GAME_API TooltipDocument DocumentOf(Ui::TooltipSource source);
[[nodiscard]] GAME_API std::string_view WordOf(Ui::TooltipKind kind);
[[nodiscard]] GAME_API std::string_view WordOf(Ui::TooltipSource source);

// A line as `item.<name>` in data-for.
struct TooltipLineFields
{
    std::string text;
    std::string kind;
    bool bold = false;
    int left = 0;
    int top = 0;
    std::string columns; // "<first> <width>"
    int gap = 0;
};

struct TooltipFields
{
    std::string source;
    bool framed = false;
    int left = 0;
    int top = 0;
    float width = 0.0f;
    float height = 0.0f;
    int anchorX = 0;
    int anchorTop = 0;
    int anchorBottom = 0;
    std::vector<TooltipLineFields> lines;
    std::vector<TooltipLineFields> cells;
};

class GAME_API TooltipModel // one per document
{
public:
    explicit TooltipModel(TooltipDocument document);
    // The model keeps pointers to its own variables.
    TooltipModel(const TooltipModel&) = delete;
    TooltipModel& operator=(const TooltipModel&) = delete;
    TooltipModel(TooltipModel&&) = delete;
    TooltipModel& operator=(TooltipModel&&) = delete;
    ~TooltipModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // Every field from `view`, each that differs from what the document shows marked Changed. Only `helps` has cells.
    void Fill(const Ui::TooltipView& view);

private:
    TooltipDocument m_document;
    Gui::GuiModel m_model;
    // What the document shows.
    TooltipFields m_shown;
    std::vector<Gui::GuiRecord> m_lines;
    std::vector<Gui::GuiRecord> m_cells;
};

class GAME_API TooltipWindows
{
public:
    // Those of `documents` (season1's where the skin lacks one), each on its own model and layers. `host` outlives it.
    [[nodiscard]] static Core::Expected<std::unique_ptr<TooltipWindows>, std::string>
    Open(Gui::GuiHost& host, std::span<const TooltipDocument> documents);
    // Closes them.
    ~TooltipWindows();
    TooltipWindows(const TooltipWindows&) = delete;
    TooltipWindows& operator=(const TooltipWindows&) = delete;
    TooltipWindows(TooltipWindows&&) = delete;
    TooltipWindows& operator=(TooltipWindows&&) = delete;

    // The view's document filled and laid out on `canvas`; false, and nothing done, if it is not open.
    [[nodiscard]] bool Show(const Ui::TooltipView& view, const Render::CanvasTransform& canvas);
    // The document of `source`, as last shown, into `list`; nothing if it is not open.
    void Draw(Ui::TooltipSource source, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    struct Window
    {
        std::unique_ptr<TooltipModel> model;
        // After the model, which it reads.
        std::unique_ptr<DocumentLayers> layers;
    };

    TooltipWindows();
    [[nodiscard]] Window& WindowOf(Ui::TooltipSource source);

    // By TooltipDocument; an empty one is not open.
    std::array<Window, TooltipDocuments.size()> m_windows;
};
} // namespace Client::GameGui
