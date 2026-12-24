#include "Gui/QuestWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/InventoryWindows.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/QuestView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/Text/FontSet.h"
#include "Ui/GameDialogs.h"

#include <array>
#include <cstddef>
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
using Quests::QuestView;

// The places the game asks about: the window's corner and size, the character window's quest button, the close and the
// finish buttons, the list's tabs (not chosen and chosen) and the first asked item's 3D box.
constexpr std::string_view WindowZone = "ventana";
constexpr std::string_view ButtonZone = "boton";
constexpr std::string_view CloseZone = "cerrar";
constexpr std::string_view FinishZone = "terminar";
constexpr std::string_view TabZone = "pestana";
constexpr std::string_view ChosenTabZone = "pestana-elegida";
constexpr std::string_view ItemsZone = "objetos";
constexpr std::array<std::string_view, 7> QuestZones{WindowZone, ButtonZone,    CloseZone, FinishZone,
                                                     TabZone,    ChosenTabZone, ItemsZone};

std::string FinishWord(Quests::FinishKind kind)
{
    switch (kind)
    {
    case Quests::FinishKind::Normal:
        return "normal";
    case Quests::FinishKind::Missing:
        return "faltan";
    case Quests::FinishKind::Pressed:
        return "apretado";
    }
    return "normal";
}

std::string FinishLabelWord(Quests::FinishLabelKind kind)
{
    switch (kind)
    {
    case Quests::FinishLabelKind::Complete:
        return "completa";
    case Quests::FinishLabelKind::LastPresent:
        return "ultimo-tiene";
    case Quests::FinishLabelKind::LastMissing:
        return "ultimo-falta";
    }
    return "completa";
}

// A mu-text's `font`.
std::string FontWord(Render::Text::FontKind font)
{
    switch (font)
    {
    case Render::Text::FontKind::Normal:
        return "normal";
    case Render::Text::FontKind::Bold:
        return "bold";
    case Render::Text::FontKind::BigBold:
        return "bigbold";
    case Render::Text::FontKind::OtherFace12:
        return "other12";
    case Render::Text::FontKind::Credits:
        return "credits";
    }
    return "normal";
}

template <typename Item, typename Visit> void EachLineField(Item& shown, const QuestLineItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("top", shown.top, view.top);
}

template <typename Item, typename Visit> void EachTextField(Item& shown, const QuestTextItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
}

template <typename Item, typename Visit> void EachAnswerField(Item& shown, const QuestAnswerItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("top", shown.top, view.top);
    visit("kind", shown.kind, view.kind);
}

template <typename Item, typename Visit> void EachAskedField(Item& shown, const QuestAskedItem& view, Visit& visit)
{
    visit("text", shown.text, view.text);
    visit("kind", shown.kind, view.kind);
}

constexpr auto EachLine = [](auto& item, const QuestLineItem& other, auto& visit)
{ EachLineField(item, other, visit); };
constexpr auto EachText = [](auto& item, const QuestTextItem& other, auto& visit)
{ EachTextField(item, other, visit); };
constexpr auto EachAnswer = [](auto& item, const QuestAnswerItem& other, auto& visit)
{ EachAnswerField(item, other, visit); };
constexpr auto EachAsked = [](auto& item, const QuestAskedItem& other, auto& visit)
{ EachAskedField(item, other, visit); };

using LineList = FieldList<QuestLineItem, decltype(EachLine)>;
using TextList = FieldList<QuestTextItem, decltype(EachText)>;
using AnswerList = FieldList<QuestAnswerItem, decltype(EachAnswer)>;
using AskedList = FieldList<QuestAskedItem, decltype(EachAsked)>;

// The window's head and the dialog's text.
template <typename Visit>
void EachHeadField(QuestFields& shown, const QuestFields& view, QuestRecords& records, Visit& visit)
{
    visit("window", shown.window, view.window);
    visit("beside", shown.beside, view.beside);
    visit("closeHelpShown", shown.closeHelpShown, view.closeHelpShown);
    visit("closeHelpText", shown.closeHelpText, view.closeHelpText);
    visit("title", shown.title, view.title);
    visit("questName", shown.questName, view.questName);
    visit("titleShown", shown.titleShown, view.titleShown);
    visit("questNameShown", shown.questNameShown, view.questNameShown);
    visit("lines", LineList{.shown = shown.lines, .records = records.lines, .each = EachLine}, view.lines);
    visit("linesBold", shown.linesBold, view.linesBold);
    visit("answers", AnswerList{.shown = shown.answers, .records = records.answers, .each = EachAnswer}, view.answers);
}

// The finish button with the asked items, or the zen.
template <typename Visit>
void EachFinishField(QuestFields& shown, const QuestFields& view, QuestRecords& records, Visit& visit)
{
    visit("finishShown", shown.finishShown, view.finishShown);
    visit("finish", shown.finish, view.finish);
    visit("finishLabel", shown.finishLabel, view.finishLabel);
    visit("askedItems", AskedList{.shown = shown.askedItems, .records = records.askedItems, .each = EachAsked},
          view.askedItems);
    visit("finishLabelKind", shown.finishLabelKind, view.finishLabelKind);
    visit("zenShown", shown.zenShown, view.zenShown);
    visit("zenLabel", shown.zenLabel, view.zenLabel);
    visit("zenAmount", shown.zenAmount, view.zenAmount);
    visit("zenKind", shown.zenKind, view.zenKind);
    visit("zenFont", shown.zenFont, view.zenFont);
}

// The list and the character window's button.
template <typename Visit>
void EachListField(QuestFields& shown, const QuestFields& view, QuestRecords& records, Visit& visit)
{
    static const std::array<std::string, 3> TabNames = ArrayFieldNames<3>("tabName");
    visit("tab", shown.tab, view.tab);
    EachArrayField(TabNames, shown.tabNames, view.tabNames, visit);
    visit("state", shown.state, view.state);
    visit("thirdTabLines", TextList{.shown = shown.thirdTabLines, .records = records.thirdTabLines, .each = EachText},
          view.thirdTabLines);
    visit("thirdTabCount", shown.thirdTabCount, view.thirdTabCount);
    visit("buttonShown", shown.buttonShown, view.buttonShown);
    visit("buttonOpen", shown.buttonOpen, view.buttonOpen);
    visit("buttonHelpShown", shown.buttonHelpShown, view.buttonHelpShown);
    visit("buttonHelpText", shown.buttonHelpText, view.buttonHelpText);
}

template <typename Visit>
void EachField(QuestFields& shown, const QuestFields& view, QuestRecords& records, Visit& visit)
{
    EachHeadField(shown, view, records, visit);
    EachFinishField(shown, view, records, visit);
    EachListField(shown, view, records, visit);
}

// The dialog's rows, the finish button with its asked items and the zen.
void FillTheDialogFields(QuestFields& fields, const QuestView& view)
{
    int top = view.linesTop;
    for (const std::string& line : view.lines)
    {
        fields.lines.push_back(QuestLineItem{.text = line, .top = top});
        top += Ui::DialogLineStep;
    }
    fields.linesBold = view.linesBold;
    for (const Quests::QuestRow& answer : view.answers)
        fields.answers.push_back(
            QuestAnswerItem{.text = answer.text, .top = answer.top, .kind = answer.hovered ? "encima" : "normal"});
    fields.finishShown = view.finishShown;
    fields.finish = FinishWord(view.finish);
    fields.finishLabel = view.finishLabel;
    for (const Quests::AskedItem& item : view.askedItems)
        fields.askedItems.push_back(QuestAskedItem{.text = item.text, .kind = item.missing ? "falta" : "tiene"});
    fields.finishLabelKind = FinishLabelWord(view.finishLabelKind);
    fields.zenShown = view.zenShown;
    fields.zenLabel = view.zenLabel;
    fields.zenAmount = view.zenAmount;
    fields.zenKind = std::string(KindOf(view.zenKind));
    fields.zenFont = FontWord(view.zenFont);
}

QuestFields FieldsOf(const QuestView& view)
{
    QuestFields fields;
    fields.window = view.window;
    fields.beside = view.beside;
    fields.closeHelpShown = view.closeHelp.shown;
    fields.closeHelpText = view.closeHelp.text;
    fields.title = view.title;
    fields.questName = view.questName;
    fields.titleShown = view.titleShown;
    fields.questNameShown = view.questNameShown;
    FillTheDialogFields(fields, view);
    fields.tab = view.tab;
    fields.tabNames = view.tabNames;
    fields.state = view.state;
    for (const std::string& line : view.thirdTabLines)
        fields.thirdTabLines.push_back(QuestTextItem{.text = line});
    fields.thirdTabCount = view.thirdTabCount;
    fields.buttonShown = view.buttonShown;
    fields.buttonOpen = view.buttonOpen;
    fields.buttonHelpShown = view.buttonHelp.shown;
    fields.buttonHelpText = view.buttonHelp.text;
    return fields;
}
} // namespace

QuestModel::QuestModel()
{
    FieldBinder bind(m_model);
    EachField(m_shown, m_shown, m_records, bind);
    for (const std::string_view zone : QuestZones)
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& QuestModel::Model()
{
    return m_model;
}

void QuestModel::Fill(const QuestView& view)
{
    FieldFiller fill(m_model);
    EachField(m_shown, FieldsOf(view), m_records, fill);
}

Core::Expected<std::unique_ptr<QuestWindows>, std::string> QuestWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<QuestWindows> windows(new QuestWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), QuestDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

QuestWindows::QuestWindows() = default;

QuestWindows::~QuestWindows() = default;

std::optional<Kernel::QuestLayout> QuestWindows::Show(const QuestView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    const std::optional<Gui::GuiBox> window = m_layers->ZoneBox(0, WindowZone);
    if (!window.has_value())
        return std::nullopt;
    Kernel::QuestLayout layout;
    const Kernel::LayoutBox corner = LayoutBoxOf(*window, 0, 0);
    (view.beside ? m_corners.beside : m_corners.alone) = corner;
    layout.alone = m_corners.alone;
    layout.beside = m_corners.beside;
    // The button and the items' column are screen places; the rest are from the window's corner.
    const auto read = [this](std::string_view zone, int index, int cornerX, int cornerY, Kernel::LayoutBox& box)
    {
        if (const std::optional<Gui::GuiBox> found = m_layers->ZoneBox(0, zone, index))
            box = LayoutBoxOf(*found, cornerX, cornerY);
    };
    read(ButtonZone, -1, 0, 0, layout.button);
    read(ItemsZone, -1, 0, 0, layout.items);
    read(CloseZone, -1, corner.left, corner.top, layout.close);
    read(FinishZone, -1, corner.left, corner.top, layout.finish);
    for (std::size_t tab = 0; tab < layout.tabs.size(); ++tab)
    {
        read(TabZone, static_cast<int>(tab), corner.left, corner.top, layout.tabs[tab]);
        read(ChosenTabZone, static_cast<int>(tab), corner.left, corner.top, layout.chosenTabs[tab]);
    }
    return layout;
}

void QuestWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
