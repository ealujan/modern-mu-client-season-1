#include "Gui/TooltipWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/TooltipView.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
// In TooltipKind's and TooltipSource's order.
constexpr std::array<std::string_view, 11> KindWords{"normal",   "opcion", "falta",   "dorado",   "excelente", "aviso",
                                                     "arcangel", "nota",   "tu-fila", "conjunto", "apagado"};
constexpr std::array<std::string_view, 11> SourceWords{"objeto", "reparar",      "mascota",  "habilidad",
                                                       "orden",  "estado",       "conjunto", "cartel",
                                                       "teclas", "ayuda-objeto", "retrato"};

struct EachLineField
{
    template <typename Line, typename Visit>
    void operator()(Line& shown, const TooltipLineFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("kind", shown.kind, view.kind);
        visit("bold", shown.bold, view.bold);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("columns", shown.columns, view.columns);
        visit("gap", shown.gap, view.gap);
    }
};

using LineRecords = FieldList<TooltipLineFields, EachLineField>;

// The records the document reads: `cells` null where the document has none.
struct Records
{
    const LineRecords& lines;
    const LineRecords* cells = nullptr;
};

template <typename Visit>
void EachField(TooltipFields& shown, const TooltipFields& view, const Records& records, Visit& visit)
{
    visit("source", shown.source, view.source);
    visit("framed", shown.framed, view.framed);
    visit("left", shown.left, view.left);
    visit("top", shown.top, view.top);
    visit("width", shown.width, view.width);
    visit("height", shown.height, view.height);
    visit("anchorX", shown.anchorX, view.anchorX);
    visit("anchorTop", shown.anchorTop, view.anchorTop);
    visit("anchorBottom", shown.anchorBottom, view.anchorBottom);
    visit("lines", records.lines, view.lines);
    if (records.cells != nullptr)
        visit("cells", *records.cells, view.cells);
}

std::vector<TooltipLineFields> LinesOf(const std::vector<Ui::TooltipLineView>& lines)
{
    std::vector<TooltipLineFields> fields;
    fields.reserve(lines.size());
    for (const Ui::TooltipLineView& line : lines)
        fields.push_back({.text = line.text,
                          .kind = std::string(WordOf(line.kind)),
                          .bold = line.bold,
                          .left = line.left,
                          .top = line.top,
                          .columns = std::format("{} {}", line.firstColumn, line.columns),
                          .gap = line.gap});
    return fields;
}

TooltipFields FieldsOf(const Ui::TooltipView& view)
{
    return TooltipFields{.source = std::string(WordOf(view.source)),
                         .framed = view.framed,
                         .left = view.left,
                         .top = view.top,
                         .width = view.width,
                         .height = view.height,
                         .anchorX = view.anchor.x,
                         .anchorTop = view.anchor.top,
                         .anchorBottom = view.anchor.bottom,
                         .lines = LinesOf(view.lines),
                         .cells = LinesOf(view.cells)};
}

std::size_t IndexOf(TooltipDocument document)
{
    return static_cast<std::size_t>(document);
}
} // namespace

TooltipDocument DocumentOf(Ui::TooltipSource source)
{
    using enum Ui::TooltipSource;
    switch (source)
    {
    case Item:
    case Repair:
    case Pet:
        return TooltipDocument::Item;
    case Skill:
    case Order:
    case Status:
        return TooltipDocument::Skill;
    case SetWindow:
    case SetLabel:
        return TooltipDocument::Set;
    case FunctionHelp:
    case ItemHelp:
    case Portrait:
        return TooltipDocument::Helps;
    }
    return TooltipDocument::Helps;
}

std::string_view WordOf(Ui::TooltipKind kind)
{
    return KindWords.at(static_cast<std::size_t>(kind));
}

std::string_view WordOf(Ui::TooltipSource source)
{
    return SourceWords.at(static_cast<std::size_t>(source));
}

TooltipModel::TooltipModel(TooltipDocument document)
    : m_document(document), m_model(std::string(TooltipModelNames.at(IndexOf(document))))
{
    FieldBinder bind(m_model);
    const LineRecords lines{.shown = m_shown.lines, .records = m_lines, .each = {}};
    const LineRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachField(m_shown, m_shown, {.lines = lines, .cells = m_document == TooltipDocument::Helps ? &cells : nullptr},
              bind);
}

Gui::GuiModel& TooltipModel::Model()
{
    return m_model;
}

void TooltipModel::Fill(const Ui::TooltipView& view)
{
    FieldFiller fill(m_model);
    const LineRecords lines{.shown = m_shown.lines, .records = m_lines, .each = {}};
    const LineRecords cells{.shown = m_shown.cells, .records = m_cells, .each = {}};
    EachField(m_shown, FieldsOf(view),
              {.lines = lines, .cells = m_document == TooltipDocument::Helps ? &cells : nullptr}, fill);
}

Core::Expected<std::unique_ptr<TooltipWindows>, std::string>
TooltipWindows::Open(Gui::GuiHost& host, std::span<const TooltipDocument> documents)
{
    std::unique_ptr<TooltipWindows> windows(new TooltipWindows());
    for (const TooltipDocument document : documents)
    {
        Window& window = windows->m_windows.at(IndexOf(document));
        window.model = std::make_unique<TooltipModel>(document);
        const std::array<std::string_view, 1> name{TooltipDocuments.at(IndexOf(document))};
        auto layers = DocumentLayers::Open(host, window.model->Model(), name);
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        window.layers = std::move(layers).Value();
    }
    return windows;
}

TooltipWindows::TooltipWindows() = default;

TooltipWindows::~TooltipWindows() = default;

TooltipWindows::Window& TooltipWindows::WindowOf(Ui::TooltipSource source)
{
    return m_windows.at(IndexOf(DocumentOf(source)));
}

bool TooltipWindows::Show(const Ui::TooltipView& view, const Render::CanvasTransform& canvas)
{
    Window& window = WindowOf(view.source);
    if (window.layers == nullptr)
        return false;
    window.model->Fill(view);
    window.layers->Show(0, canvas);
    return true;
}

void TooltipWindows::Draw(Ui::TooltipSource source, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    Window& window = WindowOf(source);
    if (window.layers != nullptr)
        window.layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
