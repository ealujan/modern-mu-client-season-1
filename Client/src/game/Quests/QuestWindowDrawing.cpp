#include "Quests/QuestWindow.h"
#include "Tables/TablesState.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Tables/QuestTable.h"
#include "Math/X87.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Items/ItemNames.h"
#include "Monsters/NpcNames.h"
#include "Kernel/WindowLayouts.h"
#include "Quests/QuestState.h"
#include "Quests/QuestView.h"
#include "Ui/HelpView.h"
#include "Quests/Quests.h"
#include "Items/UiItemDrawing.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Ui/ZenText.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/PanelRegistry.h"
#include "Tables/TextIndex.h"
#include "Tables/ItemCode.h"

#include <array>
#include <algorithm>
#include <cstddef>
#include <vector>
#include <cstdint>
#include <format>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Quests
{
namespace
{
using Render::Text::FontKind;
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::SelectFont;

// The Text.bmd texts (the address − 0x76bd1dc, over 300).
constexpr std::size_t ZenLabelText = 198;                                   // 0x76cb9e4
constexpr std::size_t FinishText = 699;                                     // 0x76f0500
constexpr std::size_t StateNotStartedText = 930;                            // 0x77013b4
constexpr std::size_t StateInProgressText = 931;                            // 0x77014e0
constexpr std::size_t StateDoneText = 932;                                  // 0x770160c
constexpr std::size_t ListCloseHelpText = Tables::Texts::CloseShortcutText; // 0x7701030
constexpr std::size_t DialogCloseHelpText = Tables::Texts::CloseText;       // 0x7706814
constexpr std::size_t FirstTabText = 1140;       // 0x77109cc (also the character button's help)
constexpr std::size_t SecondTabTitleText = 1145; // 0x7710fa8
constexpr std::size_t ThirdTabTitleText = 1146;  // 0x77110d4
constexpr std::size_t ThirdTabCountText = Tables::Texts::EntriesAllowedText; // 0x76fcb0c
constexpr std::size_t ThirdTabHeaderText = 869;                              // 0x76fcc38
constexpr std::size_t ThirdTabFirstLineText = 877;                           // 0x76fd598
constexpr std::size_t ThirdTabSecondLineText = 878;                          // 0x76fd6c4
// 0x6c64e8: the window's letter, and 0x6c64e0: tab 0's title.
constexpr std::string_view QuestKey = "T";
constexpr std::string_view QuestTitle = "Quest";

// 0x41b680: the answers without the quest, and their column (Q-C871).
constexpr std::int32_t TextTop = 0x42;
constexpr std::int32_t TextTopWithoutTheQuest = 0xfa;
constexpr std::int32_t AnswerHalfWidth = 0x6a;
// 0x41b810: the requested items.
constexpr double ItemStep = 25.0;
constexpr std::int32_t ItemGroupSize = Tables::ItemModelsPerGroup;
constexpr std::uint8_t ItemEntry = 1;
// 0x41bedc and 0x41c322: the quest name's box.
constexpr std::uint32_t QuestNameBox = 150;
// 0x41be06..0x41be25: the NPC of quest 2 with a class 3 or 4 hero and 0x6eeda8.
constexpr std::size_t SpecialNpcQuest = 2;

using Math::F32;
using Math::Truncate;

// The turn: the context, the quest it reads and the view it fills.
struct Turn
{
    Ui::GameHudContext& context;
    const QuestState& quest;
    const Tables::TablesState& tables;
    const Kernel::QuestLayout& layout;
    QuestView& view;
};

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

Core::Expected<const Tables::QuestRecord*, std::string> RecordOf(const QuestState& quest, std::size_t record,
                                                                 std::string_view where)
{
    if (record >= quest.records.size())
    {
        return Core::Unexpected(std::format("{}: la misión {} está fuera de los {} registros de +0xc (Q-C842)", where,
                                            record, quest.records.size()));
    }
    return &quest.records[record];
}

// 0x5b1c70(type, level, buffer) from 0x41b924 (Items::ItemNameOf, the milestone 5 one), with the stack buffer
// ([EBP − 0x7c]) uninitialized: if 0x5b1c70 writes nothing (the 0x1c17 or the 0x1c18 with a level other than 0 and 1,
// and the other unnamed levels), "%s x %d" reads it anyway and MuRet cuts (Q-C874). The type, group · 0x200 + index,
// goes past 0xffff with a group of 128 or more and reads outside Item.bmd.
Core::Expected<std::string, std::string> QuestItemNameOf(const Ui::GameHudContext& context,
                                                         const Tables::TablesState& tables, Tables::ItemCode type,
                                                         std::int32_t level)
{
    constexpr Tables::ItemCode FirstQuestItem = Tables::ItemCodes::ScrollOfTheEmperor;
    constexpr Tables::ItemCode SecondQuestItem = Tables::ItemCodes::BrokenSword;
    constexpr std::int32_t LastType = std::numeric_limits<std::uint16_t>::max();
    if (Number(type) < 0 || Number(type) > LastType)
        return Core::Unexpected(std::format("0x5b1c76: el tipo {:#x} lee fuera de Item.bmd", Number(type)));
    const Monsters::NpcNameTable* names = &tables.npcNames;
    if (!Items::ItemNameIsWritten(type, level, names))
    {
        const char* where = type == FirstQuestItem ? "0x5b1cb1" : type == SecondQuestItem ? "0x5b1cf3" : "0x41b924";
        return Core::Unexpected(std::format("{}: con el nivel {}, 0x5b1c70 no escribe el nombre del {:#x} y 0x41b810 "
                                            "lo lee de la pila sin iniciar (Q-C874)",
                                            where, level, Number(type)));
    }
    return Items::ItemNameOf(context.items, context.texts, names, type, level);
}

void SetColors(Ui::GameHudContext& context, Render::PackedColor text, Render::PackedColor background = {})
{
    context.hud.textColors = Render::Text::TextColors{.text = text, .background = background};
}

// What 0x623690 leaves: the measure of the text it centres.
void KeepCentered(Ui::GameHudContext& context, std::string_view text)
{
    KeepTheMeasure(context, text, 0);
}

void KeepBoxed(Ui::GameHudContext& context, std::string_view text, std::uint32_t designWidth)
{
    KeepTheMeasure(context, text, Ui::WindowDrawing::BoxWidth(context, designWidth));
}

// 0x41b810: the items the class is asked for in the current quest, in order, each with its type, how many and level.
template <typename Visit>
Core::Expected<void, std::string> ForEachAskedItem(const QuestState& quest, const Visit& visit)
{
    const auto read = RecordOf(quest, quest.current, "0x41b88e");
    if (!read.HasValue())
        return Core::Unexpected(read.Error());
    const Tables::QuestRecord& record = *read.Value();
    // 0x41b88e and 0x41b9af: the signed count, read on every turn; more than 16 would go on into the conditions.
    if (record.entryCount > static_cast<std::int16_t>(Tables::QuestEntryCount))
        return Core::Unexpected(std::format("0x41b8b0: {} pedidos pasan los 16 del registro", record.entryCount));
    for (std::int16_t e = 0; e < record.entryCount; ++e)
    {
        const auto index = static_cast<std::size_t>(e);
        const Tables::QuestEntry& entry = record.entries[index];
        if (QuestClassFlagOf(record, index, quest.characterClass) == 0 || entry.kind != ItemEntry)
            continue;
        const Tables::ItemCode type{entry.itemGroup * ItemGroupSize + entry.itemIndex};
        if (auto visited = visit(type, std::int32_t{entry.itemCount}, std::int32_t{entry.itemLevel});
            !visited.HasValue())
            return visited;
    }
    return {};
}

// 0x41b810(1, 1): in bold and without background, "%s x %d" colored by whether they are missing (0x558410). False if
// one is missing.
Core::Expected<bool, std::string> FillTheAskedNames(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    bool all = true;
    SelectFont(context, FontKind::Bold);
    context.hud.textColors.background = Render::PackedColor{};
    const auto add = [&](Tables::ItemCode type, std::int32_t count,
                         std::int32_t level) -> Core::Expected<void, std::string>
    {
        const bool missing = MissingQuestItems(context.world.Inventory(), type, count, level) != 0;
        context.hud.textColors.text = missing ? QuestColors::MissingItem : QuestColors::Answer;
        all = all && !missing;
        auto name = QuestItemNameOf(context, turn.tables, type, level);
        if (!name.HasValue())
            return Core::Unexpected(std::move(name).Error());
        // 0x6c64c0, "%s x %d".
        const std::string line = std::format("{} x {}", name.Value(), count);
        KeepTheMeasure(context, line, 0);
        turn.view.askedItems.push_back(AskedItem{.text = Core::DecodeWindows1252(line), .missing = missing});
        return {};
    };
    if (auto walked = ForEachAskedItem(turn.quest, add); !walked.HasValue())
        return Core::Unexpected(std::move(walked).Error());
    return all;
}

// The label takes the body's colour with every item, else the last asked item's: the answers' with it there.
FinishLabelKind FinishLabelKindOf(const std::vector<AskedItem>& items)
{
    if (std::ranges::none_of(items, [](const AskedItem& item) { return item.missing; }))
        return FinishLabelKind::Complete;
    return items.back().missing ? FinishLabelKind::LastMissing : FinishLabelKind::LastPresent;
}

// 0x41bb03..0x41bb84: the finish button's click, over it, is spent on release. The mouse against the floats on the
// x87; its top counts from the corner's, which in the original is always 0 (Q-C872).
bool PressTheFinish(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const Kernel::LayoutBox& finish = turn.layout.finish;
    const float left = F32(static_cast<double>(static_cast<float>(turn.quest.x)) + finish.left);
    const auto top = static_cast<float>(turn.quest.y + finish.top);
    Kernel::MouseState& mouse = context.world.Mouse();
    if (!Ui::WindowDrawing::MouseInBox(context.mouse, left, top, finish.width, finish.height) || !mouse.pendingClick)
        return false;
    if (mouse.releasedClick)
    {
        mouse.pendingClick = false;
        mouse.leftHeld = false;
    }
    return true;
}

// 0x41baa5..0x41bbf8.
Core::Expected<void, std::string> FillTheFinish(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    bool all = false;
    if (context.world.Panels().delegated.quest != 0)
    {
        auto asked = FillTheAskedNames(turn);
        if (!asked.HasValue())
            return Core::Unexpected(std::move(asked).Error());
        all = asked.Value();
    }
    turn.view.finishShown = true;
    turn.view.finish = all ? FinishKind::Normal : FinishKind::Missing;
    // With one missing, the label keeps the colour of the last name.
    turn.view.finishLabelKind = FinishLabelKindOf(turn.view.askedItems);
    if (all)
        context.hud.textColors.text = QuestColors::Body;
    if (PressTheFinish(turn))
        turn.view.finish = FinishKind::Pressed;
    SelectFont(context, FontKind::Normal);
    auto finish = TextOf(context, FinishText, "0x41bbd5");
    if (!finish.HasValue())
        return Core::Unexpected(std::move(finish).Error());
    KeepCentered(context, finish.Value());
    turn.view.finishLabel = Core::DecodeWindows1252(finish.Value());
    return {};
}

// 0x41bc0b..0x41bcca: the zen the quest requires, like the inventory's.
Core::Expected<void, std::string> FillTheRequiredZen(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    context.hud.textColors = QuestColors::Zen;
    auto label = TextOf(context, ZenLabelText, "0x41bc88");
    if (!label.HasValue())
        return Core::Unexpected(std::move(label).Error());
    turn.view.zenShown = true;
    turn.view.zenFont = context.hud.dcFont;
    KeepTheMeasure(context, label.Value(), 0);
    turn.view.zenLabel = Core::DecodeWindows1252(label.Value());
    context.hud.textColors.text = Ui::ZenColor(turn.quest.zen);
    const std::string amount = Ui::FormatZen(turn.quest.zen);
    KeepTheMeasure(context, amount, 0);
    turn.view.zenAmount = Core::DecodeWindows1252(amount);
    turn.view.zenKind = Ui::ZenKindOf(turn.quest.zen);
    return {};
}

// The close button's help, with the mouse over it: Text.bmd's `index`, with the list's key if it has one.
Core::Expected<void, std::string> FillTheCloseHelp(Turn& turn, std::size_t index, std::string_view where)
{
    Ui::GameHudContext& context = turn.context;
    const Kernel::LayoutBox& close = turn.layout.close;
    const float left = F32(static_cast<double>(turn.quest.x) + close.left);
    const float top = F32(static_cast<double>(turn.quest.y) + close.top);
    if (!Ui::WindowDrawing::MouseInBox(context.mouse, left, top, close.width, close.height))
        return {};
    auto format = TextOf(context, index, where);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    std::string help(format.Value());
    if (index == ListCloseHelpText)
    {
        const std::array<std::string_view, 1> key{QuestKey};
        help = Ui::PlaceArguments(format.Value(), key);
    }
    turn.view.closeHelp = Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(help)};
    Ui::WindowDrawing::LeaveTheCloseHelp(context);
    return {};
}

// 0x41bdbe..0x41bf60: the name of the quest's NPC and the quest's; the special NPC, without the quest's.
Core::Expected<void, std::string> FillTheDialogNames(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const QuestState& quest = turn.quest;
    SelectFont(context, FontKind::Normal);
    SetColors(context, QuestColors::NpcName);
    // 0x41bde0..0x41be04: the hero's whole class (+0x1d4), without the & 7.
    const std::uint8_t heroClass = context.world.Hero().characterClass;
    const bool special = (heroClass == 4 || heroClass == 3) && quest.byte6eeda8 != 0;
    const auto npcRecord = RecordOf(quest, special ? SpecialNpcQuest : quest.current, "0x41be7c");
    if (!npcRecord.HasValue())
        return Core::Unexpected(npcRecord.Error());
    // 0x41be9e: 0x554180 with the NULL of 0x54ebb0 does not draw and measures lstrlen(NULL), 0 characters.
    const std::optional<std::string> npc = Monsters::NpcNameOf(turn.tables.npcNames, npcRecord.Value()->npcType);
    if (npc)
    {
        Ui::WindowDrawing::KeepTheTitleMeasure(context, *npc);
        turn.view.titleShown = true;
        turn.view.title = Core::DecodeWindows1252(*npc);
    }
    else
        KeepTheMeasure(context, {}, 0);
    context.hud.textColors.text = QuestColors::QuestName;
    turn.view.questNameShown = !special;
    if (special)
        return {};
    const auto current = RecordOf(quest, quest.current, "0x41bf04");
    if (!current.HasValue())
        return Core::Unexpected(current.Error());
    const std::string_view name = Tables::NameOf(*current.Value());
    KeepBoxed(context, name, QuestNameBox);
    turn.view.questName = Core::DecodeWindows1252(name);
    return {};
}

// 0x41b72e..0x41b7e0: the answers in bold, each non-empty one on its line, in red the one under the mouse no more than
// 0x6a from x + 0x6a (Q-C871). The DC keeps the last one's color, empty or not.
void FillTheAnswers(Turn& turn, std::int32_t top)
{
    Ui::GameHudContext& context = turn.context;
    const Ui::DialogBoxState& box = context.world.DialogBox();
    // The signed division, which truncates toward 0.
    const std::int32_t hovered = (context.mouse.y - top) / Ui::DialogLineStep;
    SelectFont(context, FontKind::Bold);
    const std::int64_t distance = static_cast<std::int64_t>(turn.quest.x) + AnswerHalfWidth - context.mouse.x;
    const bool overTheAnswers = (distance < 0 ? -distance : distance) <= AnswerHalfWidth;
    for (std::int32_t answer = 0; answer < box.answerCount; ++answer)
    {
        const bool red = hovered == answer && overTheAnswers;
        context.hud.textColors.text = red ? QuestColors::HoveredAnswer : QuestColors::Answer;
        const std::string_view text = Ui::DialogAnswer(box, static_cast<std::size_t>(answer));
        if (text.empty())
            continue;
        KeepCentered(context, text);
        turn.view.answers.push_back(QuestRow{.text = Core::DecodeWindows1252(text), .top = top, .hovered = red});
        top += Ui::DialogLineStep;
    }
}

// 0x41b680(withAnswers): the dialog lines from ((7 − answers − lines) · 0x12) / 2 + 0x42, with whatever font there is.
void FillTheQuestText(Turn& turn, bool withAnswers)
{
    Ui::GameHudContext& context = turn.context;
    const Ui::DialogBoxState& box = context.world.DialogBox();
    SetColors(context, QuestColors::Body);
    std::int32_t top =
        ((static_cast<std::int32_t>(Ui::DialogRowCount) - box.answerCount - box.lineCount) * Ui::DialogLineStep) / 2 +
        TextTop;
    turn.view.linesTop = top;
    turn.view.linesBold = context.hud.dcFont == FontKind::Bold;
    for (std::int32_t row = 0; row < box.lineCount; ++row)
    {
        const std::string_view line = Ui::DialogRow(box, static_cast<std::size_t>(row));
        KeepCentered(context, line);
        turn.view.lines.push_back(Core::DecodeWindows1252(line));
        top += Ui::DialogLineStep;
    }
    if (!withAnswers)
        return;
    if (turn.quest.currentState != QuestInProgress && context.world.Panels().delegated.quest == QuestDialogWindow)
        top = TextTopWithoutTheQuest;
    FillTheAnswers(turn, top);
}

// 0x41ba20.
Core::Expected<void, std::string> FillTheDialog(Turn& turn)
{
    SetColors(turn.context, QuestColors::Body);
    if (turn.quest.currentState == QuestInProgress)
    {
        if (auto finish = FillTheFinish(turn); !finish.HasValue())
            return finish;
    }
    else if (turn.quest.currentState == QuestAvailable)
    {
        if (auto zen = FillTheRequiredZen(turn); !zen.HasValue())
            return zen;
    }
    if (auto help = FillTheCloseHelp(turn, DialogCloseHelpText, "0x41bd9f"); !help.HasValue())
        return help;
    if (auto names = FillTheDialogNames(turn); !names.HasValue())
        return names;
    FillTheQuestText(turn, true);
    return {};
}

// The title of the list's tab, in bold.
void FillTheTitle(Turn& turn, std::string_view title)
{
    SetColors(turn.context, QuestColors::TabTitle.text, QuestColors::TabTitle.background);
    SelectFont(turn.context, FontKind::Bold);
    Ui::WindowDrawing::KeepTheTitleMeasure(turn.context, title);
    turn.view.titleShown = true;
    turn.view.title = Core::DecodeWindows1252(title);
}

// 0x41c2a0, tab 0.
Core::Expected<void, std::string> FillTheFirstTab(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const QuestState& quest = turn.quest;
    FillTheTitle(turn, QuestTitle);
    context.hud.textColors.text = QuestColors::QuestName;
    const auto reached = RecordOf(quest, quest.reached, "0x41c349");
    if (!reached.HasValue())
        return Core::Unexpected(reached.Error());
    const std::string_view name = Tables::NameOf(*reached.Value());
    KeepBoxed(context, name, QuestNameBox);
    turn.view.questNameShown = true;
    turn.view.questName = Core::DecodeWindows1252(name);
    FillTheQuestText(turn, false);
    SelectFont(context, FontKind::BigBold);
    SetColors(context, QuestColors::Answer);
    std::size_t state = 0;
    switch (quest.currentState)
    {
    case QuestNotStarted:
    case QuestAvailable:
    case QuestConditionFailed:
        state = StateNotStartedText;
        break;
    case QuestInProgress:
        state = StateInProgressText;
        break;
    case QuestDone:
        state = StateDoneText;
        break;
    default:
        return {};
    }
    auto text = TextOf(context, state, "0x41c3b8");
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    KeepCentered(context, text.Value());
    turn.view.state = Core::DecodeWindows1252(text.Value());
    return {};
}

// 0x41c420 and the start of 0x41c4a0: the tab's title in bold.
Core::Expected<void, std::string> FillTheTabTitle(Turn& turn, std::size_t title, std::string_view where)
{
    SetColors(turn.context, QuestColors::TabTitle.text, QuestColors::TabTitle.background);
    SelectFont(turn.context, FontKind::Bold);
    auto text = TextOf(turn.context, title, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    FillTheTitle(turn, text.Value());
    return {};
}

// 0x41c4a0, tab 2: the header (869 with 3 and texts 1146 and 1140), two lines (877 and 878) and the count at +6 + tab
// (868), from the 9F.
Core::Expected<void, std::string> FillTheThirdTab(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    const QuestState& quest = turn.quest;
    if (auto title = FillTheTabTitle(turn, ThirdTabTitleText, "0x41c502"); !title.HasValue())
        return title;
    SetColors(context, QuestColors::Answer);
    const std::array<std::size_t, 5> indices{ThirdTabHeaderText, ThirdTabTitleText, FirstTabText, ThirdTabFirstLineText,
                                             ThirdTabSecondLineText};
    std::array<std::string_view, 5> texts{};
    for (std::size_t i = 0; i < indices.size(); ++i)
    {
        auto text = TextOf(context, indices[i], "0x41c528");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        texts[i] = text.Value();
    }
    const std::array<std::string_view, 3> header{"3", texts[1], texts[2]};
    const std::string placed = Ui::PlaceArguments(texts[0], header);
    KeepCentered(context, placed);
    context.hud.textColors.text = QuestColors::Body;
    KeepCentered(context, texts[3]);
    KeepCentered(context, texts[4]);
    SelectFont(context, FontKind::BigBold);
    auto format = TextOf(context, ThirdTabCountText, "0x41c5c7");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    // 0x41c5c2: the byte +6 + tab, with the tab at 2.
    const std::string count = std::to_string(quest.flags[quest.tab]);
    const std::array<std::string_view, 1> arguments{count};
    const std::string counted = Ui::PlaceArguments(format.Value(), arguments);
    KeepCentered(context, counted);
    turn.view.thirdTabLines = {Core::DecodeWindows1252(placed), Core::DecodeWindows1252(texts[3]),
                               Core::DecodeWindows1252(texts[4])};
    turn.view.thirdTabCount = Core::DecodeWindows1252(counted);
    return {};
}

// 0x41c7b4..0x41c8d1: the three tabs' names, white or the chosen one's.
Core::Expected<void, std::string> FillTheTabs(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    turn.view.tab = turn.quest.tab;
    SelectFont(context, FontKind::Normal);
    context.hud.textColors.background = Render::PackedColor{};
    for (std::size_t tab = 0; tab < turn.view.tabNames.size(); ++tab)
    {
        context.hud.textColors.text = tab == turn.quest.tab ? QuestColors::Answer : QuestColors::ListTab;
        auto text = TextOf(context, FirstTabText + tab, "0x41c897");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        KeepCentered(context, text.Value());
        turn.view.tabNames[tab] = Core::DecodeWindows1252(text.Value());
    }
    return {};
}

// 0x41c600.
Core::Expected<void, std::string> FillTheList(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    SetColors(context, QuestColors::Body);
    if (auto tabs = FillTheTabs(turn); !tabs.HasValue())
        return tabs;
    // 0x41c8dd..0x41c9e3: the close button's help, text 927 with "T".
    if (auto help = FillTheCloseHelp(turn, ListCloseHelpText, "0x41c9ab"); !help.HasValue())
        return help;
    turn.view.questNameShown = false;
    switch (turn.quest.tab)
    {
    case 0:
        return FillTheFirstTab(turn);
    case 1:
    {
        auto title = FillTheTabTitle(turn, SecondTabTitleText, "0x41c479");
        context.hud.textColors.text = QuestColors::QuestName;
        return title;
    }
    case 2:
        return FillTheThirdTab(turn);
    default:
        return {};
    }
}

// 0x41ca7e..0x41cb44: the character window's quest button and, with the mouse over it, its help: text 1140 and "(T)".
Core::Expected<void, std::string> FillTheButton(Turn& turn)
{
    Ui::GameHudContext& context = turn.context;
    turn.view.buttonShown = true;
    turn.view.buttonOpen = turn.view.window != 0;
    const Kernel::LayoutBox& button = turn.layout.button;
    if (!Ui::WindowDrawing::MouseInBox(context.mouse, static_cast<float>(button.left), static_cast<float>(button.top),
                                       button.width, button.height))
        return {};
    auto name = TextOf(context, FirstTabText, "0x41cb10");
    if (!name.HasValue())
        return Core::Unexpected(std::move(name).Error());
    // 0x6c64ec, "%s(%s)".
    turn.view.buttonHelp =
        Ui::HelpView{.shown = true, .text = Core::DecodeWindows1252(std::format("{}({})", name.Value(), QuestKey))};
    Ui::WindowDrawing::LeaveTheCloseHelp(context);
    return {};
}

// The window's turn's reads of the game, in their order, with their writes of the DC and the mouse and their errors.
Core::Expected<void, std::string> FillTheQuestWindow(Turn& turn, Ui::PanelRegistry& panels)
{
    const std::uint8_t window = turn.context.world.Panels().delegated.quest;
    turn.view.window = window;
    turn.view.beside = turn.quest.x == turn.layout.beside.left;
    if (window == QuestDialogWindow)
    {
        if (auto dialog = FillTheDialog(turn); !dialog.HasValue())
            return dialog;
    }
    else if (window == QuestListWindow)
    {
        if (auto list = FillTheList(turn); !list.HasValue())
            return list;
    }
    if (!panels.IsOpen(Ui::CharacterPanel))
        return {};
    return FillTheButton(turn);
}

// The batch as the ported window left it for the next ported piece: the normal blend and white. The quest button alone
// draws with what there is and leaves it.
void LeaveTheBatch(Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
}

// 0x41b810(state, 0): each asked item in the box of the layout's column, every 25 (0x5e1480 with the level << 3).
Core::Expected<void, std::string> DrawTheAskedItems(Ui::GameHudContext& context, const QuestState& quest,
                                                    std::uint8_t state)
{
    if (context.world.Panels().delegated.quest == 0 || quest.currentState != state)
        return {};
    const Kernel::LayoutBox& column = quest.layout.items;
    auto y = static_cast<float>(column.top);
    return ForEachAskedItem(
        quest,
        [&](Tables::ItemCode type, std::int32_t /*count*/, std::int32_t level) -> Core::Expected<void, std::string>
        {
            const Items::UiItemBox box{.x = static_cast<float>(column.left),
                                       .y = y,
                                       .width = static_cast<float>(column.width),
                                       .height = static_cast<float>(column.height)};
            if (auto drawn =
                    Items::DrawUiItem(context, box, type, static_cast<std::uint32_t>(level) << 3u, 0, 0, false);
                !drawn.HasValue())
                return Core::Unexpected(drawn.Error());
            y = F32(static_cast<double>(y) + ItemStep);
            return {};
        });
}
} // namespace

Core::Expected<void, std::string> DrawTheQuestWindow(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                     QuestState& quest, const Tables::TablesState& tables)
{
    QuestView view;
    const Kernel::QuestLayout layout = quest.layout;
    Turn turn{.context = context, .quest = quest, .tables = tables, .layout = layout, .view = view};
    if (auto filled = FillTheQuestWindow(turn, panels); !filled.HasValue())
        return filled;
    if (view.window == QuestDialogWindow || view.window == QuestListWindow)
        LeaveTheBatch(context.sprites);
    if (!quest.ports.show)
        return {};
    if (const std::optional<Kernel::QuestLayout> shown = quest.ports.show(view))
        quest.layout = *shown;
    return {};
}

Core::Expected<void, std::string> DrawTheQuestItems(Ui::GameHudContext& context, const QuestState& quest,
                                                    const Tables::TablesState& /*tables*/)
{
    const std::uint8_t window = context.world.Panels().delegated.quest;
    if (window == QuestDialogWindow)
        return DrawTheAskedItems(context, quest, QuestInProgress);
    if (quest.byte21380 == 0 || window != QuestListWindow)
        return {};
    // 0x41ba02..0x41ba16: +0x21381 at 0 is state 1; at 1, state 2.
    if (quest.byte21381 == 0)
        return DrawTheAskedItems(context, quest, QuestInProgress);
    if (quest.byte21381 == 1)
        return DrawTheAskedItems(context, quest, QuestDone);
    return {};
}
} // namespace Client::Quests
