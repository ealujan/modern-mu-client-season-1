#include "Tooltips/GameTooltips.h"

#include "Core/Expected.h"
#include "Core/TextCodec.h"
#include "Render/CanvasTransform.h"
#include "Tooltips/TooltipBox.h"
#include "Tables/ItemSetTables.h"
#include "Tables/TextTable.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/TooltipView.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Tooltips/ItemTooltips.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/ShownName.h"
#include "Tooltips/SkillTooltip.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ItemState.h"
#include "Kernel/TradeState.h"
#include "Tables/TextIndex.h"
#include "Render/BlendMode.h"
#include "Tooltips/TooltipsTexts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Tooltips
{
namespace
{
using Render::BlendMode;

// 0x5af36f: the 0x467060 mode that all the bodies use, centered in the box.
constexpr std::int32_t CenteredMode = 2;
// 0x40e850: the set window, 0x78 wide, at (x + 0x5f, y + 0x28) of the inventory, with background 0x64.
// 0x5f7dfe: the warning of selling something valuable, and the dialog's item box (0x6ba6ac, 0x6ba458, 0x6ba630 and
// 0x6ba6a8) where the mouse shows the cursor item's tooltip at (0x109, 0x78).
constexpr std::int32_t SaleWarning = 1;
constexpr std::int32_t SaleItemLeft = 245;
constexpr std::int32_t SaleItemRight = 285;
constexpr std::int32_t SaleItemTop = 115;
constexpr std::int32_t SaleItemBottom = 175;
constexpr std::int32_t SaleItemTooltipX = 0x109;
constexpr std::int32_t SaleItemTooltipY = 0x78;
constexpr std::int32_t SetWindowWidth = 0x78;
constexpr std::int32_t SetWindowDx = 0x5f;
constexpr std::int32_t SetWindowDy = 0x28;
constexpr Render::PackedColor SetWindowBackground{0x64};
// The Text.bmd texts (the address − 0x76bd1dc, over 300): the set's "%s %s" and "%s %s %s" carry them after the name
// (0x770ce08 and 0x76c8c30).
constexpr std::size_t SetTitleText = Tables::Texts::OutfitText;
constexpr std::size_t SetLabelTailText = Texts::BlankText;
// 0x40d530: the texts of a set's options.
constexpr std::size_t FirstStatOptionText = Texts::StrengthIncreaseText;
constexpr std::size_t MagicDamageOptionText = Texts::MagicDamagePercentText;
constexpr std::size_t SecondOptionBase = 949;
constexpr std::size_t IgnoreDefenseOptionText = 970;
constexpr std::size_t ShieldDefenseOptionText = 984;
constexpr std::size_t TwoHandedOptionText = 983;
constexpr std::size_t ThirdOptionBase = 947;
constexpr std::uint8_t LastStatOption = 6;
constexpr std::uint8_t MagicDamageOption = 7;
constexpr std::uint8_t LastSecondOption = 0x14;
constexpr std::uint8_t IgnoreDefenseOption = 0x15;
constexpr std::uint8_t ShieldDefenseOption = 0x16;
constexpr std::uint8_t TwoHandedOption = 0x17;
constexpr std::uint8_t LastSetOption = 0x23;
// ItemSetOption.bmd (05, "Las tablas de los conjuntos"): +0x20 the six option pairs, +0x2c their values, +0x38 and
// +0x3a the two extras with their values, +0x3c the pieces + 1 (0xff unused), +0x3d the full set's five and +0x42 their
// values.
constexpr std::size_t SetPairOptions = 0x20;
constexpr std::size_t SetPairValues = 0x2c;
constexpr std::size_t SetPairCount = 6;
constexpr std::size_t SetExtraEnd = 8;
constexpr std::size_t SetExtraOptions = 0x32;
constexpr std::size_t SetExtraValues = 0x34;
constexpr std::size_t SetFullOptions = 0x35;
constexpr std::size_t SetFullValues = 0x3a;
constexpr std::size_t SetLabelSlots = 13;
constexpr std::size_t SetUsedByte = 0x3c;
constexpr std::uint8_t NoSetOption = 0xff;
// 0x40e850 writes three "\n" and 0x40eca0 four lines before the options.
constexpr std::size_t SetWindowFirstLine = 3;
constexpr std::size_t SetLabelFirstLine = 4;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// The "\n" lines and the "%s %s" title of the set window (0x40e94b.. and 0x40ea9e..).
void WriteNewLine(TooltipLines& lines, std::size_t& next)
{
    lines.text[next] = "\n";
    lines.colors[next] = TooltipWhite;
    lines.bold[next] = 0;
    ++next;
}

void WriteSetTitle(TooltipLines& lines, std::size_t& next, std::string_view name, std::string_view title)
{
    lines.text[next] = Crt::Sprintf("%s %s", name, title);
    lines.colors[next] = TooltipGold;
    lines.bold[next] = 1;
    ++next;
}

struct SetWindowTitles
{
    std::int32_t first = 0;
    std::int32_t second = 0;
    std::int32_t pieces = 0;
    std::string firstName;
    std::string secondName;
    std::string_view title;
};

// The titles before option `i`: the first class's at 0, the second's at its start and, with +0x9307, the other's.
void WriteTheSetTitles(TooltipLines& lines, std::size_t& next, std::int32_t i, const SetWindowTitles& titles)
{
    if (i == 0 && titles.first > 0)
        WriteSetTitle(lines, next, titles.firstName, titles.title);
    else if (i == titles.first && titles.second > 0)
    {
        WriteNewLine(lines, next);
        WriteSetTitle(lines, next, titles.secondName, titles.title);
    }
    else if (titles.pieces != 0)
    {
        // 0x40e9c5..0x40ea64: with +0x9307, the other class's title at +0x9307 from the end of each one.
        if (titles.first > 0 && titles.first - titles.pieces == i)
        {
            WriteNewLine(lines, next);
            WriteSetTitle(lines, next, titles.secondName, titles.title);
        }
        else if (titles.second > 0 && titles.second - titles.pieces == i)
        {
            WriteNewLine(lines, next);
            WriteSetTitle(lines, next, titles.firstName, titles.title);
        }
    }
}

// 0x40e850(x, y), a thiscall on [0x6eed3c]: with +0x9304 and some option in the list, the worn sets with their
// options, and +0x9304 back at 0.
Core::Expected<void, std::string> DrawTheSetWindow(Ui::GameHudContext& context, std::int32_t x, std::int32_t y)
{
    Player::ItemSetState& sets = context.world.ItemSets();
    if (sets.byte9304 == 0)
        return {};
    const Player::ItemSetOptionList& list = sets.list;
    if (list.count9348 == 0 && list.count9349 == 0)
        return {};
    const auto title = TextOf(context, SetTitleText, "0x40e995");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    TooltipLines& lines = context.hud.tooltip;
    context.hud.textColors =
        Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}, .background = SetWindowBackground};
    std::size_t next = 0;
    for (std::size_t i = 0; i < SetWindowFirstLine; ++i)
        WriteNewLine(lines, next);
    const Core::TextEncoding data = context.world.Encodings().data;
    const SetWindowTitles titles{.first = list.count9348,
                                 .second = list.count9349,
                                 .pieces = sets.byte9307,
                                 .firstName = Kernel::ShownName(sets.names[0], data),
                                 .secondName = Kernel::ShownName(sets.names[1], data),
                                 .title = title.Value()};
    for (std::int32_t i = 0; i < titles.first + titles.second; ++i)
    {
        const auto entry = static_cast<std::size_t>(i);
        if (entry >= Player::ItemSetOptionCapacity)
            return Core::Unexpected(std::format("0x40eb01: la ventana del set lee la entrada {} de 16 (las marcas de "
                                                "+0x937c como opciones)",
                                                entry));
        if (next + 3 > TooltipLineCount)
            return Core::Unexpected(std::string("0x40eb23: la ventana del set pasa de 30 renglones (el original "
                                                "escribe sobre el ítem del cursor, 0x7879f80)"));
        WriteTheSetTitles(lines, next, i, titles);
        const std::array<std::uint8_t, 3>& option = list.entries[entry];
        const auto value = static_cast<std::uint8_t>(static_cast<std::uint32_t>(list.values[entry]) & 0xffu);
        const auto written = WriteTheSetOption(context.texts, lines.text[next], option[0], value);
        if (!written.HasValue())
            return Core::Unexpected(written.Error());
        if (!written.Value())
            continue;
        lines.colors[next] = TooltipOption;
        lines.bold[next] = 0;
        ++next;
    }
    const std::int32_t boxX = x + SetWindowDx;
    const std::int32_t boxY = y + SetWindowDy;
    if (auto drawn = PutTheTooltip(context, TooltipBox{.source = Ui::TooltipSource::SetWindow,
                                                       .x = boxX,
                                                       .y = boxY,
                                                       .count = static_cast<std::int32_t>(next),
                                                       .width = SetWindowWidth,
                                                       .mode = CenteredMode,
                                                       .anchor = {.x = boxX, .top = boxY, .bottom = boxY}});
        !drawn.HasValue())
        return drawn;
    sets.byte9304 = 0;
    return {};
}

// The item of 0x78abaa8: the grid cell (the inventory's, the trade's or the personal shops') or the equipment slot.
Kernel::ItemState* HoveredItemOf(Kernel::WorldState& world)
{
    const Ui::HoveredItem& hovered = world.GameUi().hoveredItem;
    switch (hovered.place)
    {
    case Ui::HoveredItem::Place::InventoryCell:
        return hovered.index < world.Inventory().cells.size() ? &world.Inventory().cells[hovered.index] : nullptr;
    case Ui::HoveredItem::Place::Equipment:
        return hovered.index < world.OwnCharacter().equipment.size() ? &world.OwnCharacter().equipment[hovered.index]
                                                                     : nullptr;
    case Ui::HoveredItem::Place::OwnTradeCell:
    case Ui::HoveredItem::Place::OtherTradeCell:
    {
        Kernel::TradeState& trade = world.Trade();
        auto& cells = hovered.place == Ui::HoveredItem::Place::OwnTradeCell ? trade.ownGrid : trade.otherGrid;
        return hovered.index < cells.size() ? &cells[hovered.index] : nullptr;
    }
    case Ui::HoveredItem::Place::ShopCell:
        return hovered.index < world.Inventory().secondCells.size() ? &world.Inventory().secondCells[hovered.index]
                                                                    : nullptr;
    case Ui::HoveredItem::Place::NpcGridCell:
        return hovered.index < world.NpcGrids().grid.size() ? &world.NpcGrids().grid[hovered.index] : nullptr;
    case Ui::HoveredItem::Place::ChaosBoxCell:
        return hovered.index < world.NpcGrids().chaosBox.size() ? &world.NpcGrids().chaosBox[hovered.index] : nullptr;
    case Ui::HoveredItem::Place::TrainerBoxCell:
        return hovered.index < world.NpcGrids().trainerBox.size() ? &world.NpcGrids().trainerBox[hovered.index]
                                                                  : nullptr;
    case Ui::HoveredItem::Place::None:
        return nullptr;
    }
    return nullptr;
}

} // namespace

Core::Expected<bool, std::string> WriteTheSetOption(const Tables::TextTable* texts, std::string& line,
                                                    std::uint8_t option, std::uint8_t value)
{
    std::size_t index = 0;
    if (option <= LastStatOption)
        index = FirstStatOptionText + option;
    else if (option == MagicDamageOption)
        index = MagicDamageOptionText;
    else if (option <= LastSecondOption)
        index = SecondOptionBase + option;
    else if (option == IgnoreDefenseOption)
        index = IgnoreDefenseOptionText;
    else if (option == ShieldDefenseOption)
        index = ShieldDefenseOptionText;
    else if (option == TwoHandedOption)
        index = TwoHandedOptionText;
    else if (option <= LastSetOption)
        index = ThirdOptionBase + option;
    else
        return false;
    const std::optional<std::string_view> format = Ui::TextAt(texts, index);
    if (!format)
        return Core::Unexpected(std::format("0x40d530: sin el texto {} de Text.bmd", index));
    line = Crt::Sprintf(*format, static_cast<std::int32_t>(value));
    return true;
}

namespace
{
// 0x5f7dfe..0x5f7f12: with the sale's warning (0x78abb14 at 1, the 0x98 of 0x5df417) and the mouse over the dialog's
// item, 0x5b2aa0(0x109, 0x78, the cursor's item, 0) with the own record open.
Core::Expected<void, std::string> DrawTheSaleTooltip(Ui::GameHudContext& context)
{
    if (context.mouse.x < SaleItemLeft || context.mouse.x >= SaleItemRight || context.mouse.y < SaleItemTop ||
        context.mouse.y >= SaleItemBottom)
        return {};
    Kernel::WorldState& world = context.world;
    const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
    Kernel::ItemState& item = world.Cursor().item;
    const ItemTooltipContext body{.hud = context, .x = SaleItemTooltipX, .y = SaleItemTooltipY, .item = item};
    return DrawTheItemTooltip(body);
}
} // namespace

Core::Expected<void, std::string> DrawTheTooltips(Ui::GameHudContext& context)
{
    Kernel::WorldState& world = context.world;
    const Ui::GameUiState& ui = world.GameUi();
    context.hud.durabilityWarning = 0;
    std::int32_t repairMode = world.Panels().repairMode;
    if (repairMode != 0)
    {
        repairMode = 1;
        world.Panels().repairMode = 1;
    }
    if (Kernel::ItemState* hovered = HoveredItemOf(world); hovered != nullptr)
    {
        // On the canvas of what was hovered: a window's or the bar's (ADR 0031).
        const Ui::HudCanvasScope canvas(context, ui.tooltipCanvas);
        const bool overTheInventory =
            context.mouse.x >= context.hud.inventoryX && context.mouse.x < Render::ReferenceWidth &&
            context.mouse.y >= context.hud.inventoryY && context.mouse.y < Render::ReferenceHeight;
        const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
        // The horse's tooltip writes its option (0x4225d0).
        Kernel::ItemState& item = *hovered;
        const ItemTooltipContext body{
            .hud = context, .x = ui.skillTooltipX, .y = ui.skillTooltipY, .item = item, .grid = ui.field78aba27};
        auto drawn = overTheInventory && repairMode != 0 ? DrawTheRepairTooltip(body) : DrawTheItemTooltip(body);
        if (!drawn.HasValue())
            return drawn;
    }
    else if (world.Trade().warningKind == SaleWarning)
    {
        // The sale's warning is a dialog at the screen's middle: the Hud canvas (ADR 0031).
        const Ui::HudCanvasScope center(context, Render::Canvas::Hud);
        if (auto drawn = DrawTheSaleTooltip(context); !drawn.HasValue())
            return drawn;
    }
    if (ui.skillTooltip != -1)
    {
        const Ui::HudCanvasScope canvas(context, ui.tooltipCanvas);
        if (auto drawn = DrawTheSkillTooltip(context, ui.skillTooltipX, ui.skillTooltipY, ui.skillTooltip, 0);
            !drawn.HasValue())
            return drawn;
    }
    Ui::PanelRegistry panels(world, context.random);
    if (!panels.IsOpen(Ui::InventoryPanel))
        return {};
    return DrawTheSetWindow(context, context.hud.inventoryX, context.hud.inventoryY);
}

namespace
{
Core::Expected<void, std::string> WriteTheLabelOption(const Tables::TextTable* texts, TooltipLines& lines,
                                                      std::size_t& next, std::uint8_t option, std::uint8_t value)
{
    if (next >= TooltipLineCount)
        return Core::Unexpected(std::string("0x40edee: el cartel del set pasa de 30 renglones (el original "
                                            "escribe sobre el ítem del cursor, 0x7879f80)"));
    const auto written = WriteTheSetOption(texts, lines.text[next], option, value);
    if (!written.HasValue())
        return Core::Unexpected(written.Error());
    if (!written.Value())
        return {};
    lines.colors[next] = TooltipOption;
    lines.bold[next] = 0;
    ++next;
    return {};
}

Core::Expected<std::size_t, std::string>
WriteTheLabelOptions(Ui::GameHudContext& context, std::span<const std::byte, Tables::ItemSetOptionRecordSize> set)
{
    TooltipLines& lines = context.hud.tooltip;
    const auto byteAt = [&set](std::size_t offset) { return std::to_integer<std::uint8_t>(set[offset]); };
    std::size_t next = SetLabelFirstLine;
    for (std::size_t slot = 0; slot < SetLabelSlots; ++slot)
    {
        // 0x40ed11 and 0x40ed15: only the pairs have a second option. The original started it once for all the places,
        // and the sixth pair's came out again in the ones after it (Q-C592, fixed).
        std::uint8_t secondOption = NoSetOption;
        std::uint8_t secondValue = NoSetOption;
        std::uint8_t firstOption = 0;
        std::uint8_t firstValue = 0;
        if (slot < SetPairCount)
        {
            firstOption = byteAt(SetPairOptions + 2 * slot);
            secondOption = byteAt(SetPairOptions + 2 * slot + 1);
            firstValue = byteAt(SetPairValues + 2 * slot);
            secondValue = byteAt(SetPairValues + 2 * slot + 1);
        }
        else if (slot < SetExtraEnd)
        {
            firstOption = byteAt(SetExtraOptions + slot);
            firstValue = byteAt(SetExtraValues + slot);
        }
        else
        {
            firstOption = byteAt(SetFullOptions + slot);
            firstValue = byteAt(SetFullValues + slot);
        }
        if (firstOption != NoSetOption)
        {
            if (auto written = WriteTheLabelOption(context.texts, lines, next, firstOption, firstValue);
                !written.HasValue())
                return Core::Unexpected(written.Error());
        }
        if (secondOption != NoSetOption)
        {
            if (auto written = WriteTheLabelOption(context.texts, lines, next, secondOption, secondValue);
                !written.HasValue())
                return Core::Unexpected(written.Error());
        }
    }
    return next;
}
} // namespace

Core::Expected<void, std::string> DrawTheSetLabel(Ui::GameHudContext& context)
{
    Player::ItemSetState& sets = context.world.ItemSets();
    if (sets.byte9305 == 0)
        return {};
    TooltipLines& lines = context.hud.tooltip;
    lines.ClearColors();
    lines.ClearTexts();
    if (context.setOptions == nullptr)
        return Core::Unexpected(std::string("0x40ece9: el cartel del set sin ItemSetOption.bmd"));
    const std::size_t index = sets.byte9305 - 1u;
    const auto record = context.setOptions->Record(index);
    if (!record)
        return Core::Unexpected(std::format("0x40ece9: el cartel del conjunto {} lee fuera de los 64", index));
    const std::span<const std::byte, Tables::ItemSetOptionRecordSize> set = *record;
    const auto byteAt = [&set](std::size_t offset) { return std::to_integer<std::uint8_t>(set[offset]); };
    if (byteAt(SetUsedByte) == NoSetOption)
    {
        sets.byte9305 = 0;
        return {};
    }
    const auto title = TextOf(context, SetTitleText, "0x40ed26");
    if (!title.HasValue())
        return Core::Unexpected(title.Error());
    const auto tail = TextOf(context, SetLabelTailText, "0x40ed21");
    if (!tail.HasValue())
        return Core::Unexpected(tail.Error());
    // 0x40ed06..0x40ed64: it does not write the bold of these four (the previous ones' stays).
    lines.text[0] = "\n";
    lines.text[1] =
        Crt::Sprintf("%s %s %s", std::string_view(Tables::RecordName(set, context.setOptions->NameEncoding())),
                     title.Value(), tail.Value());
    lines.colors[1] = TooltipGold;
    lines.text[2] = "\n";
    lines.text[3] = "\n";
    const auto written = WriteTheLabelOptions(context, set);
    if (!written.HasValue())
        return Core::Unexpected(written.Error());
    std::size_t next = written.Value();
    if (next + 2 > TooltipLineCount)
        return Core::Unexpected(std::string("0x40ee79: el cartel del set pasa de 30 renglones (el original escribe "
                                            "sobre el ítem del cursor, 0x7879f80)"));
    lines.text[next++] = "\n";
    lines.text[next++] = "\n";
    return PutTheTooltip(context, TooltipBox{.source = Ui::TooltipSource::SetLabel,
                                             .count = static_cast<std::int32_t>(next),
                                             .mode = CenteredMode});
}
} // namespace Client::Tooltips
