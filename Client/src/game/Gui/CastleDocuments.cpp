#include "Gui/CastleDocuments.h"
#include "Gui/CastleModel.h"

#include "CastleSiege/CastleWindowView.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GridCellFields.h"
#include "Gui/NpcWindowFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ListBarFields.h"
#include "Gui/OldWindowFields.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/BoxedText.h"
#include "Ui/OldControlViews.h"
#include "Ui/Widget.h"

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
using CastleSiege::CastleButtonView;
using CastleSiege::CastleHuntView;
using CastleSiege::CastleLayer;
using CastleSiege::CastleRegistrationView;
using CastleSiege::CastleSeniorView;
using Records = std::array<std::vector<Gui::GuiRecord>, 19>;
using CastleSiege::CastleTextView;

constexpr std::array<std::string_view, 15> CastleZones{
    "ventana", "solapa",      "solapa-clic", "boton",        "lista",      "casilla", "casilla-clic", "cerrar",
    "puerta",  "puerta-clic", "estatua",     "estatua-clic", "plano-clic", "flecha",  "grilla"};
// A disabled button's kind.
constexpr std::string_view Disabled = "deshabilitado";

constexpr auto EachLine = [](auto& item, const CastleLineItem& other, auto& visit)
{
    visit("text", item.text, other.text);
    visit("columns", item.columns, other.columns);
    visit("kind", item.kind, other.kind);
    visit("slot", item.slot, other.slot);
};

constexpr auto EachTab = [](auto& item, const CastleTabItem& other, auto& visit)
{
    visit("text", item.text, other.text);
    visit("columns", item.columns, other.columns);
    visit("kind", item.kind, other.kind);
    visit("open", item.open, other.open);
    visit("tall", item.tall, other.tall);
};

constexpr auto EachNpc = [](auto& item, const CastleNpcItem& other, auto& visit)
{
    visit("shown", item.shown, other.shown);
    visit("alive", item.alive, other.alive);
    visit("chosen", item.chosen, other.chosen);
    visit("statue", item.statue, other.statue);
    visit("mode", item.mode, other.mode);
    visit("full", item.full, other.full);
    visit("life", item.life, other.life);
    visit("defense", item.defense, other.defense);
    visit("recovery", item.recovery, other.recovery);
};

constexpr auto EachHeader = [](auto& item, const CastleHeaderItem& other, auto& visit)
{
    visit("text", item.text, other.text);
    visit("left", item.left, other.left);
    visit("top", item.top, other.top);
};

struct EachRow
{
    template <typename Row, typename Visit> void operator()(Row& item, const CastleRowItem& other, Visit& visit) const
    {
        visit("top", item.top, other.top);
        visit("kind", item.kind, other.kind);
        visit("color", item.color, other.color);
        visit("name", item.name, other.name);
        visit("nameLeft", item.nameLeft, other.nameLeft);
        visit("bandLeft", item.bandLeft, other.bandLeft);
        visit("bandWidth", item.bandWidth, other.bandWidth);
        visit("first", item.first, other.first);
        visit("firstLeft", item.firstLeft, other.firstLeft);
        visit("second", item.second, other.second);
        visit("secondLeft", item.secondLeft, other.secondLeft);
        visit("third", item.third, other.third);
        visit("thirdLeft", item.thirdLeft, other.thirdLeft);
    }
};

template <typename Visit>
void EachSeniorField(CastleFields& shown, const CastleFields& view, Records& records, Visit& visit)
{
    constexpr std::array<std::string_view, 4> ArrowNames{"arrow0", "arrow1", "arrow2", "arrow3"};
    constexpr std::array<std::string_view, 7> ButtonNames{
        "actButton", "lifeButton", "defenseButton", "recoveryButton", "applyButton", "moneyButton", "craftButton"};
    visit("dead", shown.dead, view.dead);
    visit("npcs", ListOf<CastleNpcItem, decltype(EachNpc)>(shown.npcs, records[10]), view.npcs);
    visit("cells", ListOf<GridCellFields, EachGridCellField>(shown.cells, records[11]), view.cells);
    for (std::size_t arrow = 0; arrow < ArrowNames.size(); ++arrow)
        visit(ArrowNames[arrow], shown.arrows[arrow], view.arrows[arrow]);
    for (std::size_t button = 0; button < ButtonNames.size(); ++button)
        visit(ButtonNames[button],
              ListOf<OldButtonFields, EachButtonField>(shown.seniorButtons[button], records[12 + button]),
              view.seniorButtons[button]);
}

template <typename Visit> void EachField(CastleFields& shown, const CastleFields& view, Records& records, Visit& visit)
{
    visit("page", shown.page, view.page);
    visit("mode", shown.mode, view.mode);
    visit("title", shown.title, view.title);
    visit("titleColumns", shown.titleColumns, view.titleColumns);
    visit("master", shown.master, view.master);
    visit("masterColumns", shown.masterColumns, view.masterColumns);
    visit("guild", shown.guild, view.guild);
    visit("guildColumns", shown.guildColumns, view.guildColumns);
    visit("tabs", ListOf<CastleTabItem, decltype(EachTab)>(shown.tabs, records[0]), view.tabs);
    visit("lines", ListOf<CastleLineItem, decltype(EachLine)>(shown.lines, records[1]), view.lines);
    visit("headers", ListOf<CastleHeaderItem, decltype(EachHeader)>(shown.headers, records[2]), view.headers);
    visit("rows", ListOf<CastleRowItem, EachRow>(shown.rows, records[3]), view.rows);
    visit("listBar", ListOf<ListBarFields, EachListBarField>(shown.bar, records[4]), view.bar);
    visit("pageButton", ListOf<OldButtonFields, EachButtonField>(shown.button, records[5]), view.button);
    visit("allowed", shown.allowed, view.allowed);
    visit("fee", shown.fee, view.fee);
    visit("edited", shown.edited, view.edited);
    visit("unit", shown.unit, view.unit);
    visit("editedLeft", shown.editedLeft, view.editedLeft);
    visit("unitLeft", shown.unitLeft, view.unitLeft);
    visit("commitButton", ListOf<OldButtonFields, EachButtonField>(shown.commitButton, records[6]), view.commitButton);
    visit("plusButton", ListOf<OldButtonFields, EachButtonField>(shown.plusButton, records[7]), view.plusButton);
    visit("minusButton", ListOf<OldButtonFields, EachButtonField>(shown.minusButton, records[8]), view.minusButton);
    visit("enterButton", ListOf<OldButtonFields, EachButtonField>(shown.enterButton, records[9]), view.enterButton);
    visit("closeMode", shown.closeMode, view.closeMode);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
    EachSeniorField(shown, view, records, visit);
}

std::string ColumnsOf(const Ui::BoxedText& text)
{
    return text.boxed ? std::format("{} {}", text.column, text.width) : std::string();
}

std::vector<OldButtonFields> ButtonOf(const CastleButtonView& button)
{
    if (!button.shown)
        return {};
    OldButtonFields fields = ButtonFieldsOf(button.look);
    fields.font = std::string(FontNameOf(button.font));
    return {std::move(fields)};
}

// What the batch holds when the close button is drawn: the last shown button leaves it opaque, a disabled one in alpha,
// and without a button it keeps drawing without the alpha test.
std::string CloseModeAfter(const CastleButtonView& button, std::string_view withoutOne)
{
    if (!button.shown)
        return std::string(withoutOne);
    return button.look.kind == Disabled ? "alpha" : "opaque";
}

void TakeTheLines(CastleFields& fields, const std::vector<CastleTextView>& lines)
{
    for (const CastleTextView& line : lines)
    {
        if (line.slot == "cabecera")
            fields.headers.push_back({.text = line.text.text, .left = line.left, .top = line.top});
        else
            fields.lines.push_back(
                {.text = line.text.text, .columns = ColumnsOf(line.text), .kind = line.kind, .slot = line.slot});
    }
}

CastleFields FieldsOf(const CastleRegistrationView& view)
{
    CastleFields fields;
    fields.page = view.page;
    fields.title = view.title.text;
    fields.titleColumns = ColumnsOf(view.title);
    fields.master = view.master.text;
    fields.masterColumns = ColumnsOf(view.master);
    fields.guild = view.guild.text;
    fields.guildColumns = ColumnsOf(view.guild);
    for (const CastleSiege::CastleTabView& tab : view.tabs)
        fields.tabs.push_back({.text = tab.label.text, .columns = ColumnsOf(tab.label), .kind = tab.kind});
    TakeTheLines(fields, view.lines);
    if (view.list)
    {
        const Ui::OldListFrame& list = *view.list;
        fields.bar = {ListBarFieldsOf(list)};
        for (const CastleSiege::CastleGuildRowView& row : view.rows)
        {
            CastleRowItem item{.top = row.top,
                               .kind = row.kind,
                               .color = HexOf(row.color),
                               .name = row.name,
                               .nameLeft = list.left + 6,
                               .bandLeft = list.left,
                               .bandWidth = static_cast<float>(list.width) - list.thumbWidth + 1};
            const auto column = [&row](std::size_t at, std::string& text, int& left)
            {
                if (at >= row.columns.size())
                    return;
                text = row.columns[at].text;
                left = row.columns[at].left;
            };
            column(0, item.first, item.firstLeft);
            column(1, item.second, item.secondLeft);
            column(2, item.third, item.thirdLeft);
            fields.rows.push_back(std::move(item));
        }
    }
    fields.button = ButtonOf(view.button);
    fields.closeMode = CloseModeAfter(view.button, "alpha-notest");
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    return fields;
}

CastleFields FieldsOf(const CastleHuntView& view)
{
    CastleFields fields;
    fields.mode = view.mode;
    fields.title = view.title.text;
    fields.titleColumns = ColumnsOf(view.title);
    TakeTheLines(fields, view.lines);
    fields.allowed = view.allowed;
    fields.fee = view.fee;
    fields.edited = view.edited;
    fields.unit = view.unit;
    fields.editedLeft = view.editedLeft;
    fields.unitLeft = view.unitLeft;
    fields.commitButton = ButtonOf(view.buttons[0]);
    fields.plusButton = ButtonOf(view.buttons[1]);
    fields.minusButton = ButtonOf(view.buttons[2]);
    fields.enterButton = ButtonOf(view.buttons[3]);
    fields.closeMode = CloseModeAfter(view.buttons[3], "alpha");
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    return fields;
}

std::string YesOrNo(bool value)
{
    return value ? "si" : "no";
}

// The page's tab: the craft's page is the fourth with or without permission, and no page is none.
std::size_t OpenTab(const std::string& page)
{
    if (page == "puertas")
        return 0;
    if (page == "estatuas")
        return 1;
    if (page == "impuestos")
        return 2;
    return page.empty() ? 4 : 3;
}

void TakeTheTabs(CastleFields& fields, const CastleSeniorView& view)
{
    const std::size_t open = OpenTab(view.page);
    for (std::size_t tab = 0; tab < view.tabs.size(); ++tab)
    {
        const CastleSiege::CastleTabView& shown = view.tabs[tab];
        fields.tabs.push_back({.text = shown.label.text,
                               .columns = ColumnsOf(shown.label),
                               .kind = shown.kind,
                               .open = tab == open ? "elegida" : "normal",
                               .tall = YesOrNo(tab == 3 ? view.fourthTabTall : tab == open)});
    }
}

// The art goes in alpha until the first living record's bars leave the blend opaque.
void TakeTheNpcs(CastleFields& fields, const std::vector<CastleSiege::CastleNpcView>& npcs)
{
    bool opaque = false;
    for (const CastleSiege::CastleNpcView& npc : npcs)
    {
        opaque = opaque || npc.alive;
        fields.npcs.push_back({.shown = npc.shown,
                               .alive = npc.alive,
                               .chosen = YesOrNo(npc.chosen),
                               .statue = YesOrNo(npc.statue),
                               .mode = opaque ? "opaque" : "alpha-notest",
                               .full = npc.full,
                               .life = npc.life,
                               .defense = npc.defense,
                               .recovery = npc.recovery});
    }
}

CastleFields FieldsOf(const CastleSeniorView& view)
{
    CastleFields fields;
    fields.page = view.page;
    fields.title = view.title.text;
    fields.titleColumns = ColumnsOf(view.title);
    TakeTheTabs(fields, view);
    TakeTheLines(fields, view.lines);
    fields.dead = view.dead;
    TakeTheNpcs(fields, view.npcs);
    fields.cells = GridCellFieldsOf(view.cells);
    fields.arrows = view.arrows;
    for (std::size_t button = 0; button < view.buttons.size(); ++button)
        fields.seniorButtons[button] = ButtonOf(view.buttons[button]);
    fields.closeMode = view.closeMode;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    return fields;
}

// The layer's document.
std::size_t DocumentOf(CastleLayer layer)
{
    if (layer == CastleLayer::Hunt)
        return 1;
    return layer == CastleLayer::Senior ? 2 : 0;
}

bool HasTheView(CastleLayer layer, const CastleSiege::CastleViews& views)
{
    return (layer == CastleLayer::Registration && views.registration != nullptr) ||
           (layer == CastleLayer::Hunt && views.hunt != nullptr) ||
           (layer == CastleLayer::Senior && views.senior != nullptr);
}
} // namespace

CastleModel::CastleModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_records, bind);
    for (const std::string_view zone : CastleZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& CastleModel::Model()
{
    return m_model;
}

void CastleModel::Place(const CastleSiege::CastleViews& views)
{
    CastleFields fields = m_shown;
    if (views.registration != nullptr)
        fields.page = views.registration->page;
    if (views.hunt != nullptr)
        fields.mode = views.hunt->mode;
    if (views.senior != nullptr)
    {
        fields.page = views.senior->page;
        fields.dead = views.senior->dead;
    }
    Take(fields);
}

void CastleModel::Fill(const CastleRegistrationView& view)
{
    Take(FieldsOf(view));
}

void CastleModel::Fill(const CastleHuntView& view)
{
    Take(FieldsOf(view));
}

void CastleModel::Fill(const CastleSeniorView& view)
{
    Take(FieldsOf(view));
}

void CastleModel::Take(const CastleFields& fields)
{
    FieldFiller fill(m_model);
    EachField(m_shown, fields, m_records, fill);
}

Core::Expected<std::unique_ptr<CastleDocuments>, std::string> CastleDocuments::Open(Gui::GuiHost& host, Core::Log& log)
{
    std::unique_ptr<CastleDocuments> documents(new CastleDocuments());
    documents->m_log = &log;
    auto layers = DocumentLayers::Open(host, documents->m_model->Model(), CastleDocumentNames);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    documents->m_layers = std::move(layers).Value();
    return documents;
}

CastleDocuments::CastleDocuments() : m_model(std::make_unique<CastleModel>()) {}

CastleDocuments::~CastleDocuments() = default;

CastleDocuments::LaidOut CastleDocuments::LayoutOf(CastleLayer layer, const CastleSiege::CastleViews& views,
                                                   const Render::CanvasTransform& canvas)
{
    LaidOut layout{.document = DocumentOf(layer), .page = {}, .mode = {}, .canvas = canvas};
    if (layer == CastleLayer::Registration)
        layout.page = views.registration->page;
    else if (layer == CastleLayer::Hunt)
        layout.mode = views.hunt->mode;
    else
    {
        layout.page = views.senior->page;
        layout.dead = views.senior->dead;
    }
    return layout;
}

void CastleDocuments::Place(CastleLayer layer, const CastleSiege::CastleViews& views,
                            const Render::CanvasTransform& canvas)
{
    if (!HasTheView(layer, views))
        return;
    LaidOut layout = LayoutOf(layer, views, canvas);
    if (m_laidOut == layout)
        return;
    m_model->Place(views);
    m_layers->Show(layout.document, canvas);
    m_laidOut = std::move(layout);
}

bool CastleDocuments::Show(CastleLayer layer, const CastleSiege::CastleViews& views,
                           const Render::CanvasTransform& canvas)
{
    if (!HasTheView(layer, views))
    {
        m_log->Warning("the castle windows have no view for layer {}", static_cast<int>(layer));
        return false;
    }
    if (layer == CastleLayer::Registration)
        m_model->Fill(*views.registration);
    else if (layer == CastleLayer::Hunt)
        m_model->Fill(*views.hunt);
    else
        m_model->Fill(*views.senior);
    m_laidOut = LayoutOf(layer, views, canvas);
    m_layers->Show(m_laidOut->document, canvas);
    return true;
}

void CastleDocuments::Draw(CastleLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(DocumentOf(layer), canvas, list);
}

std::optional<Ui::Rect> CastleDocuments::Zone(CastleLayer layer, std::string_view zone, int index) const
{
    const std::optional<Gui::GuiBox> box = m_layers->ZoneBox(DocumentOf(layer), zone, index);
    if (!box.has_value())
        return std::nullopt;
    return RectOf(*box);
}
} // namespace Client::GameGui
