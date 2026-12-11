#include "Tooltips/GameTooltips.h"

#include "Render/CanvasTransform.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Tables/ItemSetTables.h"
#include "Tables/TextTable.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Player/ItemSetOptionList.h"
#include "Player/ItemSetState.h"
#include "Tooltips/ItemTooltips.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Tooltips/SkillTooltip.h"
#include "Tooltips/TooltipLines.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/SpikeSwitch.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Crt/SprintfFormat.h"
#include "Kernel/ItemState.h"
#include "Kernel/TradeState.h"
#include "Tables/TextIndex.h"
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
using Render::Color;

// 0x6ba26c: the box line is 1.1 times its height.
constexpr float LineHeightInverse = 0.90909088f;
// 0x6b8830: how far each line moves down, in lines.
constexpr float LineAdvance = 1.1f;
// 0x6b8a44 and 0x6b8818: the width margin and what is subtracted from the text box.
constexpr double WidthMargin = 4.0;
constexpr double TextBoxMargin = 2.0;
// Bits 0x3f4ccccd.
constexpr float BackgroundAlpha = 0.8f;
// 0x5af36f: the 0x467060 mode that all the bodies use, centered in the box, and the one of 0x5af9b0, against the edge.
constexpr std::int32_t LeftAlignedMode = 1;
constexpr std::int32_t CenteredMode = 2;
constexpr std::int32_t RightAlignedMode = 3;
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
// 0x40eb2b: an option of 0xa5 or more without the class mark goes in red.
constexpr std::uint8_t RedSetOption = 0xa5;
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

using Math::Truncate;

Render::Text::FontKind FontOf(std::int32_t bold)
{
    return bold != 0 ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal;
}

std::string_view TextOrEmpty(std::span<const char> bytes)
{
    std::size_t size = 0;
    while (size < bytes.size() && bytes[size] != '\0')
        ++size;
    return {bytes.data(), size};
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// glColor3f of the switch at 0x5af368 (the table at 0x5af4f4); with a color above 10, whatever is there.
void SetLineColor(Render::SpriteBatch& sprites, std::int32_t color)
{
    const auto rgb = [&sprites](float red, float green, float blue)
    { sprites.SetColor(Color{red, green, blue, 1.0f}); };
    switch (color)
    {
    case TooltipWhite:
    case TooltipWhiteOnBlue:
    case TooltipWhiteOnRed:
    case TooltipWhiteOnTeal:
    case TooltipGreenOnRed:
        rgb(1.0f, 1.0f, 1.0f);
        return;
    case TooltipBlue:
        rgb(0.5f, 0.7f, 1.0f);
        return;
    case TooltipRed:
        rgb(1.0f, 0.2f, 0.1f);
        return;
    case TooltipGold:
        rgb(1.0f, 0.8f, 0.1f);
        return;
    case TooltipGreen:
        rgb(0.1f, 1.0f, 0.5f);
        return;
    case TooltipPurple:
        rgb(1.0f, 0.1f, 1.0f);
        return;
    case TooltipGray:
        rgb(0.4f, 0.4f, 0.4f);
        return;
    default:
        return;
    }
}

// 0x5af3d7..0x5af42c: the text at −1 (0x5af359) and the background of colors 5, 7, 8 and 9.
Render::Text::TextColors LineColors(std::int32_t color)
{
    switch (color)
    {
    case TooltipWhiteOnBlue:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xff0000a0u}};
    case TooltipWhiteOnRed:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xffa00000u}};
    case TooltipWhiteOnTeal:
        return {.text = Render::PackedColor{0xffffffffu}, .background = Render::PackedColor{0xff0066a0u}};
    case TooltipGreenOnRed:
        return {.text = Render::PackedColor{0xff00ff00u}, .background = Render::PackedColor{0xffc83c3cu}};
    default:
        return {.text = Render::PackedColor{0xffffffffu}};
    }
}

// 0x465950(x, y, text, box, 0, mode, 0, 0x280) → 0x467060: a box of `boxPixels` columns starting at _ftol(x · rx),
// with the background (0x6c8e64) over all of it (ITextDrawer::DrawColumns, like the inventory title, Q-C710). Mode 1
// (0x467102..0x467119) puts the text at column 0 of a box of exactly `boxPixels`: against its left edge; mode 2
// (0x46711b..0x467132), at column (box − cx) / 2, with the box of Render::Text::CenterInBox; mode 3
// (0x467134..0x467144), at column box − cx of a box of exactly `boxPixels`: against its right edge. Returns how far it
// moves down: cy / ry, half if it starts with '\n'.
double DrawLine(Ui::GameHudContext& context, std::int32_t x, std::int32_t y, std::string_view text,
                std::int32_t boxPixels, std::int32_t mode)
{
    const Core::PixelSize screen = context.sprites.Screen();
    const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
    const Render::Text::TextStyle style{.font = context.hud.dcFont, .colors = context.hud.textColors};
    // Spike: in an ordered RmlUi window (the tooltips), one of its pieces.
    const auto columns = [&](std::int32_t first, std::int32_t count)
    {
        if (!Ui::WindowDrawing::RecordTheOrderedTextColumns(context.sprites, style, x, y, text, first, count))
            context.text.DrawColumns(x, y, text, style, first, count);
    };
    if (mode == LeftAlignedMode)
    {
        columns(0, boxPixels);
    }
    else if (mode == CenteredMode)
    {
        const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(boxPixels, extent.width);
        columns(-placed.textColumn, placed.width);
    }
    else
        columns(extent.width - boxPixels, boxPixels);
    const double rows = static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(screen));
    return !text.empty() && text.front() == '\n' ? rows / 2.0 : rows;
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
    std::string_view firstName;
    std::string_view secondName;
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
    const SetWindowTitles titles{.first = list.count9348,
                                 .second = list.count9349,
                                 .pieces = sets.byte9307,
                                 .firstName = TextOrEmpty(sets.names[0]),
                                 .secondName = TextOrEmpty(sets.names[1]),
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
        if (auto written = WriteTheSetOption(context.texts, lines.text[next], option[0], value); !written.HasValue())
            return written;
        lines.colors[next] = option[0] >= RedSetOption && option[1] == 0 ? TooltipRed : TooltipBlue;
        lines.bold[next] = 0;
        ++next;
    }
    if (auto drawn = DrawTheTooltipBox(context, x + SetWindowDx, y + SetWindowDy, static_cast<std::int32_t>(next),
                                       SetWindowWidth, CenteredMode, 1);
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

struct TooltipMeasure
{
    float widest = 0.0f;
    std::int32_t full = 0;
    std::int32_t half = 0;
    std::int32_t cy = 0;
    std::int32_t count = 0;
};

// 0x5af0c5..0x5af139: the measure, up to the first empty line.
TooltipMeasure MeasureTheLines(Ui::GameHudContext& context, std::int32_t count)
{
    const TooltipLines& lines = context.hud.tooltip;
    TooltipMeasure measure{.count = count};
    for (std::int32_t i = 0; i < count; ++i)
    {
        const auto line = static_cast<std::size_t>(i);
        if (lines.text[line].empty())
        {
            measure.count = i;
            break;
        }
        context.hud.dcFont = FontOf(lines.bold[line]);
        const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, lines.text[line]);
        if (measure.widest < static_cast<float>(extent.width))
            measure.widest = static_cast<float>(extent.width);
        measure.cy = extent.height;
        if (lines.text[line].front() == '\n')
            ++measure.half;
        else
            ++measure.full;
    }
    return measure;
}

struct TooltipFrame
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    float width = 0.0f;
    float height = 0.0f;
};

// 0x5af1f5..0x5af2da: the four edges and the background, without texture.
void DrawTheFrame(Render::SpriteBatch& sprites, const TooltipFrame& frame)
{
    sprites.SetColor(Color{0.0f, 0.0f, 0.0f, 1.0f});
    const auto top = static_cast<float>(static_cast<double>(frame.top) - 1.0);
    const auto edge = static_cast<float>(static_cast<double>(frame.left) - 1.0);
    const auto tall = static_cast<float>(static_cast<double>(frame.height) + 1.0);
    Ui::WindowDrawing::OrderedColorQuad(sprites, edge, top, static_cast<float>(static_cast<double>(frame.width) + 1.0),
                                        1.0f);
    Ui::WindowDrawing::OrderedColorQuad(sprites, edge, top, 1.0f, tall);
    Ui::WindowDrawing::OrderedColorQuad(
        sprites, static_cast<float>(static_cast<double>(edge) + static_cast<double>(frame.width) + 1.0), top, 1.0f,
        tall);
    Ui::WindowDrawing::OrderedColorQuad(
        sprites, edge, static_cast<float>(static_cast<double>(top) + static_cast<double>(frame.height) + 1.0),
        static_cast<float>(static_cast<double>(frame.width) + 2.0), 1.0f);
    sprites.SetColor(Color{0.0f, 0.0f, 0.0f, BackgroundAlpha});
    Ui::WindowDrawing::OrderedColorQuad(sprites, static_cast<float>(frame.left), static_cast<float>(frame.top),
                                        frame.width, frame.height);
    sprites.EnableTexture();
}

struct TooltipText
{
    std::int32_t count = 0;
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t boxPixels = 0;
    std::int32_t textMode = 0;
};

// 0x5af2e0..0x5af4c5: the lines.
void DrawTheLines(Ui::GameHudContext& context, const TooltipText& box)
{
    const TooltipLines& lines = context.hud.tooltip;
    const double ry = Render::RatioY(context.sprites.Screen());
    const auto textX = static_cast<float>(box.left + 1);
    auto textY = static_cast<float>(box.top);
    for (std::int32_t i = 0; i < box.count; ++i)
    {
        const auto line = static_cast<std::size_t>(i);
        const std::string& text = lines.text[line];
        context.hud.dcFont = FontOf(lines.bold[line]);
        double down = 0.0;
        if (text.front() == '\n' || text == " ")
        {
            const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, text);
            down = static_cast<double>(extent.height) / ry / (text.front() == '\n' ? 2.0 : 1.0);
        }
        else
        {
            const std::int32_t color = lines.colors[line];
            SetLineColor(context.sprites, color);
            context.hud.textColors = LineColors(color);
            down = DrawLine(context, Truncate(static_cast<double>(textX)), Truncate(static_cast<double>(textY)), text,
                            box.boxPixels, box.textMode);
        }
        textY = static_cast<float>(static_cast<double>(textY) + down * static_cast<double>(LineAdvance));
    }
}
} // namespace

Core::Expected<void, std::string> DrawTheTooltipBox(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                    std::int32_t count, std::int32_t widthOverride,
                                                    std::int32_t textMode, std::int32_t frame)
{
    if (textMode != LeftAlignedMode && textMode != CenteredMode && textMode != RightAlignedMode)
        return Core::Unexpected(std::format("0x5af471: la caja de los tooltips con el modo {} de 0x467060", textMode));
    if (count > static_cast<std::int32_t>(TooltipLineCount))
        return Core::Unexpected(
            std::format("0x5af0c5: la caja de {} renglones lee más allá de los 30 (0x7879f80)", count));
    Render::SpriteBatch& sprites = context.sprites;
    const Core::PixelSize screen = sprites.Screen();
    const double rx = Render::RatioX(screen);
    const double ry = Render::RatioY(screen);
    const TooltipMeasure measure = MeasureTheLines(context, count);
    count = measure.count;
    const auto height = static_cast<float>((static_cast<double>(measure.half) * static_cast<double>(measure.cy) * 0.5 +
                                            static_cast<double>(measure.full * measure.cy)) /
                                           (ry * static_cast<double>(LineHeightInverse)));
    sprites.SetBlend(BlendMode::Alpha);
    double measured = static_cast<double>(measure.widest) / rx;
    if (widthOverride > 0)
        measured = static_cast<double>(widthOverride) / rx * 2.0;
    const auto width = static_cast<float>(measured + WidthMargin);
    std::int32_t left = Truncate(static_cast<double>(x) - static_cast<double>(width) * 0.5);
    if (left < 0)
        left = 0;
    const double right = screen.width > 0 ? static_cast<double>(screen.width) / rx : 0.0;
    if (static_cast<double>(left) + static_cast<double>(width) > right)
        left = Truncate(right - static_cast<double>(width) - 1.0);
    if (frame == 1)
        DrawTheFrame(sprites, TooltipFrame{.left = left, .top = y, .width = width, .height = height});
    DrawTheLines(context, TooltipText{.count = count,
                                      .left = left,
                                      .top = y,
                                      .boxPixels = Truncate((static_cast<double>(width) - TextBoxMargin) * rx),
                                      .textMode = textMode});
    sprites.SetColor(Color{1.0f, 1.0f, 1.0f, 1.0f});
    sprites.SetBlend(BlendMode::Opaque);
    return {};
}

Core::Expected<void, std::string> WriteTheSetOption(const Tables::TextTable* texts, std::string& line,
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
        return {};
    const std::optional<std::string_view> format = Ui::TextAt(texts, index);
    if (!format)
        return Core::Unexpected(std::format("0x40d530: sin el texto {} de Text.bmd", index));
    line = Crt::Sprintf(*format, static_cast<std::int32_t>(value));
    return {};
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

namespace
{
// Spike: the tooltip as an ordered RmlUi window on its canvas's layer, unless another window is being recorded.
void OpenTheTooltipSpike(std::optional<Ui::WindowDrawing::SpikeScope>& spike, Ui::GameHudContext& context,
                         Render::Canvas canvas)
{
    if (Ui::SpikeRecording() != nullptr)
        return;
    if (canvas == Render::Canvas::Left)
        spike.emplace(context.sprites, "tooltips-left", Ui::SpikeTooltipsLeftLayer, 0, 0, true);
    else if (canvas == Render::Canvas::Center)
        spike.emplace(context.sprites, "tooltips-center", Ui::SpikeTooltipsCenterLayer, 0, 0, true);
    else if (canvas == Render::Canvas::Right)
        spike.emplace(context.sprites, "tooltips-right", Ui::SpikeTooltipsRightLayer, 0, 0, true);
}

// Spike: the frame's tooltips on their canvases' layers. A layer draws once a frame, so the item's (or the sale's),
// the skill's and the set window share the one of their canvas; a canvas left and taken again stays ported.
class TooltipSpikes
{
public:
    explicit TooltipSpikes(Ui::GameHudContext& context) : m_context(context) {}

    void On(Render::Canvas canvas)
    {
        if (m_scope && m_canvas == canvas)
            return;
        m_scope.reset();
        const auto bit = static_cast<std::uint32_t>(1U << static_cast<std::uint32_t>(canvas));
        if ((m_used & bit) != 0)
            return;
        m_used |= bit;
        m_canvas = canvas;
        OpenTheTooltipSpike(m_scope, m_context, canvas);
    }

private:
    Ui::GameHudContext& m_context;
    std::optional<Ui::WindowDrawing::SpikeScope> m_scope;
    Render::Canvas m_canvas = Render::Canvas::Center;
    std::uint32_t m_used = 0;
};
} // namespace

Core::Expected<void, std::string> DrawTheTooltips(Ui::GameHudContext& context)
{
    Kernel::WorldState& world = context.world;
    const Ui::GameUiState& ui = world.GameUi();
    context.sprites.SetBlend(BlendMode::Opaque);
    context.hud.durabilityWarning = 0;
    std::int32_t repairMode = world.Panels().repairMode;
    if (repairMode != 0)
    {
        repairMode = 1;
        world.Panels().repairMode = 1;
    }
    TooltipSpikes spikes(context);
    if (Kernel::ItemState* hovered = HoveredItemOf(world); hovered != nullptr)
    {
        // On the canvas of what was hovered: a window's or the bar's (ADR 0031).
        const Ui::HudCanvasScope canvas(context, ui.tooltipCanvas);
        spikes.On(ui.tooltipCanvas);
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
        // The sale's warning is a dialog at the screen's middle: the center canvas (ADR 0031).
        const Ui::HudCanvasScope center(context, Render::Canvas::Center);
        spikes.On(Render::Canvas::Center);
        if (auto drawn = DrawTheSaleTooltip(context); !drawn.HasValue())
            return drawn;
    }
    if (ui.skillTooltip != -1)
    {
        const Ui::HudCanvasScope canvas(context, ui.tooltipCanvas);
        spikes.On(ui.tooltipCanvas);
        if (auto drawn = DrawTheSkillTooltip(context, ui.skillTooltipX, ui.skillTooltipY, ui.skillTooltip, 0);
            !drawn.HasValue())
            return drawn;
    }
    Ui::PanelRegistry panels(world, context.random);
    if (!panels.IsOpen(Ui::InventoryPanel))
        return {};
    // The stage's canvas, the right one.
    spikes.On(Render::Canvas::Right);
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
    if (auto written = WriteTheSetOption(texts, lines.text[next], option, value); !written.HasValue())
        return written;
    lines.colors[next] = TooltipBlue;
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
    // 0x40ed11 and 0x40ed15: the second option and its value start at 0xff, and after the sixth pair that pair's remain
    // (Q-C592).
    std::uint8_t secondOption = NoSetOption;
    std::uint8_t secondValue = NoSetOption;
    for (std::size_t slot = 0; slot < SetLabelSlots; ++slot)
    {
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
    lines.text[1] = Crt::Sprintf("%s %s %s", std::string_view(Tables::RecordName(set)), title.Value(), tail.Value());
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
    return DrawTheTooltipBox(context, 0, 0, static_cast<std::int32_t>(next), 0, CenteredMode, 1);
}
} // namespace Client::Tooltips
