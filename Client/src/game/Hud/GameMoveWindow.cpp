#include "Hud/GameMoveWindow.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Hud/Dialogs/DialogViewDrawing.h"
#include "Hud/MoveWindowView.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/CharacterClass.h"
#include "Tables/MoveRequirements.h"
#include "Models/LogicalAccess.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Kernel/ActorState.h"
#include "Chat/GameChat.h"
#include "Tables/TablesState.h"
#include "Ui/UiCanvas.h"
#include "Ui/DialogZones.h"
#include "Ui/Widget.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/HudText.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Chat/ChatCommands.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/KitColors.h"
#include "Tables/TextIndex.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

namespace Client::Hud
{
namespace
{
// The Text.bmd texts (the address − 0x76bd1dc, over 300): the title (0x7701738), the three columns (0x7701864,
// 0x7701990 and 0x7701abc) and the bottom row (0x7706814).
constexpr std::size_t TitleText = 933;
constexpr std::size_t NameColumnText = 934;
constexpr std::size_t LevelColumnText = Tables::Texts::MinimumLevelText;
constexpr std::size_t ZenColumnText = Tables::Texts::ValueText;
constexpr std::size_t CloseText = Tables::Texts::CloseText;
// 0x448fe4..0x449050
constexpr std::int32_t ExtraHeight = 0x3c;
// 0x44864e and 0x4491d5: the first row (one row's height plus 0x1a; the text, one pixel lower).
constexpr std::int32_t FirstRowTop = 0x1a;
constexpr std::int32_t FirstRowText = 0x1b;
// 0x448780 and 0x449550: the PK from which it does not move (the hero's +0x375, unsigned).
constexpr std::uint8_t OutlawPk = 6;
// 0x6b8c64: 2/3 of the level for classes 3 and 4 (+0xb of the own record, & 7).
constexpr float LevelFactor = 0.6666666865348816f;
constexpr Kernel::CharacterClass FirstScaledClass = Kernel::CharacterClass::MagicGladiator;
constexpr Kernel::CharacterClass SecondScaledClass = Kernel::CharacterClass::DarkLord;
// 0x6c8e5c's colors.
constexpr Render::PackedColor TitleColor{0xff1accffu};
constexpr Render::PackedColor ColumnColor{0xffffb27fu};
constexpr Render::PackedColor AllowedColor = Ui::KitColors::White;
constexpr Render::PackedColor DeniedColor{0xff1127a4u};
constexpr Render::PackedColor MissingColor{0xff1a33ffu};

// 0x448fbd..0x449050 (and 0x4485a4..0x4485ed, only the width): by the screen width (0x6d5d60), for the four design
// widths; with another, all at 0 (Q-C1842).
struct MoveColumns
{
    std::int32_t width = 0;
    std::int32_t name = 0;
    std::int32_t level = 0;
    std::int32_t zen = 0;
};

MoveColumns DesignedColumnsOf(int designWidth)
{
    switch (designWidth)
    {
    case 640:
        return MoveColumns{.width = 0xbe, .name = 0x2d, .level = 0x69, .zen = 0x9b};
    case 800:
        return MoveColumns{.width = 0xaa, .name = 0x28, .level = 100, .zen = 0x91};
    case 1024:
        return MoveColumns{.width = 0x96, .name = 0x23, .level = 0x5a, .zen = 0x82};
    default:
        return MoveColumns{.width = 0x82, .name = 0x1e, .level = 0x4b, .zen = 0x6e};
    }
}

// The columns on `layout`'s switch screen (ADR 0031): its columns are laid out for the largest design width not above
// that screen's width. The switch screen is the canvas width capped at 1,024; below 640 it falls back to the 640
// design.
MoveColumns ColumnsOf(const Render::ScreenLayout& layout)
{
    const Core::PixelSize screen = layout.SwitchScreen(Render::Canvas::Left);
    const int design = Render::DesignWidthFor(screen.width);
    const MoveColumns designed = DesignedColumnsOf(design);
    const auto atPixelSize = [&](std::int32_t x) { return Render::AtPixelSizeOf(x, design, screen); };
    return MoveColumns{.width = atPixelSize(designed.width),
                       .name = atPixelSize(designed.name),
                       .level = atPixelSize(designed.level),
                       .zen = atPixelSize(designed.zen)};
}

// 0x4485f0..0x448603 and 0x449062..0x44907a: the font's step (0x7758568) times 640 over the width, unsigned. On an
// anchored screen, the step of its letters over the canvas the window is drawn on.
std::int32_t RowOf(const Render::ScreenLayout& layout)
{
    const auto step = static_cast<std::uint32_t>(Render::Text::FontStepFor(layout));
    return static_cast<std::int32_t>(Render::ReferenceFromPixelsX(step, layout.CanvasArea(Render::Canvas::Left)));
}

struct MoveCheck
{
    // The required level, with the 2/3 of classes 3 and 4.
    std::int32_t level = 0;
    bool levelOk = false;
    bool zenOk = false;
    // The two, and the hero's PK below 6.
    bool allowed = false;
};

// 0x448657..0x448787 and 0x4491df..0x449559: with the own record open, its zen (+0xecc), level (+0xe) and class
// (+0xb); after closing it, the comparisons (the level signed, the zen unsigned).
MoveCheck CheckTheMove(Kernel::WorldState& world, std::uint8_t& ownRecordDepth, Crt::CrtRandom& random,
                       const Tables::MoveRequirement& move)
{
    std::uint32_t money = 0;
    std::int32_t level = 0;
    MoveCheck check{.level = move.level, .levelOk = false, .zenOk = false, .allowed = false};
    {
        const Models::LogicalAccess own(ownRecordDepth, random, Models::OwnRecordCloseRandoms);
        const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        money = record.zen;
        level = record.level;
        const Kernel::CharacterClass characterClass = Kernel::BaseClassOf(record.characterClass);
        // 0x448707..0x448715: FILD, FMUL by the float and ftol.
        if (characterClass == FirstScaledClass || characterClass == SecondScaledClass)
            check.level = static_cast<std::int32_t>(static_cast<double>(move.level) * static_cast<double>(LevelFactor));
    }
    const Kernel::ActorState& hero = world.Hero();
    check.levelOk = level >= check.level;
    check.zenOk = money >= move.zen;
    check.allowed = check.levelOk && check.zenOk && hero.pk < OutlawPk;
    return check;
}

// 0x6a2081: _itoa with base 10, signed.
std::string DecimalOf(std::int32_t value)
{
    return std::to_string(value);
}

// 0x448ef8..0x448f0e and 0x448f70..0x448f81: the window closed, the button and the edge off.
void CloseTheWindow(Kernel::WorldState& world)
{
    world.Panels().overlayMode = 0;
    world.Mouse().leftHeld = false;
    world.Mouse().pendingClick = false;
}

Core::Expected<std::string_view, std::string> TextOf(const Tables::TextTable* texts, std::size_t index,
                                                     std::string_view where)
{
    const std::optional<std::string_view> text = Ui::TextAt(texts, index);
    if (!text)
        return Core::Unexpected(std::format("{}: la ventana /move sin el texto {} de Text.bmd", where, index));
    return *text;
}

// The texts of the window, in the order the original reads them.
struct MoveWindowTexts
{
    std::string_view title;
    std::string_view nameColumn;
    std::string_view levelColumn;
    std::string_view zenColumn;
    std::string_view close;
};

Core::Expected<MoveWindowTexts, std::string> TheWindowTexts(const Tables::TextTable* texts)
{
    MoveWindowTexts read;
    for (const auto& [text, index, where] :
         {std::tuple{&read.title, TitleText, "0x449142"}, std::tuple{&read.nameColumn, NameColumnText, "0x449180"},
          std::tuple{&read.levelColumn, LevelColumnText, "0x44919a"},
          std::tuple{&read.zenColumn, ZenColumnText, "0x4491aa"}, std::tuple{&read.close, CloseText, "0x4496f2"}})
    {
        auto found = TextOf(texts, index, where);
        if (!found.HasValue())
            return Core::Unexpected(std::move(found).Error());
        *text = found.Value();
    }
    return read;
}

// 0x554180's measure of a text, which stays in 0x77f31b8 and 0x77f31bc: the drawing centres each text on the same one.
void MeasureTheText(Ui::GameHudContext& context, std::string_view bytes)
{
    const Render::Text::TextExtent extent = context.text.Measure(context.hud.dcFont, bytes);
    const Core::PixelSize screen = context.sprites.Screen();
    context.hud.arrowsTextWidth = Render::Text::DesignX(extent.width, screen);
    context.hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
}

// A text of the window in `kind`'s color, in UTF-8 for the view.
std::string FillTheText(Ui::GameHudContext& context, std::string_view kind, std::string_view bytes)
{
    context.hud.textColors.text = MoveColorOf(kind);
    MeasureTheText(context, bytes);
    return Core::DecodeWindows1252(bytes);
}

// The boxes of a row's and of the close row's mouse tests, from 3 to 2 short of the window's width, `top` down one row.
Ui::Rect RowBox(std::int32_t width, std::int32_t top, std::int32_t rowHeight)
{
    return {.x = 3, .y = top, .width = width - 5, .height = rowHeight};
}

// One destination's row, the `index`th, at the text's `y`.
MoveRow FillTheDestination(Ui::GameHudContext& context, const MoveWindowView& view, const Ui::DialogZones* zones,
                           int index, std::int32_t y, const Tables::MoveRequirement& move)
{
    const MoveCheck check = CheckTheMove(context.world, context.ownRecordDepth, context.random, move);
    // 0x44955b..0x4495ef: the highlight under the mouse, if it passes and nobody grabbed the mouse (0x5762eb4).
    const bool hovered =
        Ui::ZoneOfTheOpeningOr(zones, view.openings, "fila", index, RowBox(view.width, y - 1, view.rowHeight))
            .Contains({context.mouse.x, context.mouse.y});
    MoveRow row;
    row.highlighted = hovered && check.allowed && context.world.GameUi().capture == 0;
    // 0x4495f2..0x4496c6: the name, the level and the zen, each in its color.
    row.nameKind = check.allowed ? "permitido" : "denegado";
    row.levelKind = check.levelOk ? row.nameKind : "falta";
    row.zenKind = check.zenOk ? row.nameKind : "falta";
    row.name = FillTheText(context, row.nameKind, move.name);
    row.level = FillTheText(context, row.levelKind, DecimalOf(check.level));
    row.zen = FillTheText(context, row.zenKind, DecimalOf(static_cast<std::int32_t>(move.zen)));
    return row;
}

// 0x449062..0x44907a and 0x448fbd..0x449050: the window's size and the places of its columns.
MoveWindowView PlacesOf(const Ui::GameHudContext& context, std::size_t destinations)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(context.sprites.PixelScreen());
    const MoveColumns columns = ColumnsOf(layout);
    MoveWindowView view;
    view.open = true;
    view.width = columns.width;
    view.rowHeight = RowOf(layout) + 2;
    view.height = static_cast<std::int32_t>(destinations) * view.rowHeight + ExtraHeight;
    view.nameX = columns.name;
    view.levelX = columns.level;
    view.zenX = columns.zen;
    view.middle = columns.width / 2;
    view.firstRowY = view.rowHeight + FirstRowText;
    view.closeTop = view.height - view.rowHeight;
    return view;
}
} // namespace

Core::Expected<void, std::string> StepTheMoveWindow(const Ui::GameUiContext& context, const Tables::TablesState& tables,
                                                    const MovePorts* ports)
{
    Kernel::WorldState& world = context.world;
    const Render::ScreenLayout layout = Render::ScreenLayout::For(Ui::PixelScreenOf(context));
    const MoveColumns columns = ColumnsOf(layout);
    const std::int32_t row = RowOf(layout);
    const std::int32_t rowHeight = row + 2;
    const auto count = static_cast<std::int32_t>(tables.moves.size());
    const std::int32_t bottom = count * rowHeight + ExtraHeight;
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    // 0x448619..0x448633.
    if (x >= 1 && x < columns.width + 1 && y >= 1 && y < bottom + 1)
        world.GameUi().mouseOnUi = 1;
    // Whether the mouse is where the document put a row or the close row (the original's box without it). A skin may
    // put one outside the window: the mouse on it is the window's too.
    const auto mouseOn = [&](std::string_view zone, int index, std::int32_t top)
    {
        const bool on = Ui::ZoneOfTheOpeningOr(ports != nullptr ? ports->zones : nullptr, world.Panels().moveOpenings,
                                               zone, index, RowBox(columns.width, top, rowHeight))
                            .Contains({x, y});
        if (on)
            world.GameUi().mouseOnUi = 1;
        return on;
    };
    std::int32_t rowTop = rowHeight + FirstRowTop;
    int index = 0;
    for (const Tables::MoveRequirement& move : tables.moves)
    {
        const MoveCheck check = CheckTheMove(world, world.OwnRecordDepth(), context.random, move);
        // 0x44876c..0x4487a9.
        const bool onTheRow = mouseOn("fila", index, rowTop);
        if (check.allowed && onTheRow && world.Mouse().leftHeld)
        {
            // 0x4487d7..0x4488d3: text 260, a space and the name of +4.
            if (context.chat == nullptr)
                return Core::Unexpected(
                    std::string("0x4487d7: el destino de la ventana /move sin la entrada del chat"));
            auto command = TextOf(context.texts, Chat::MoveCommandText, "0x4487e7");
            if (!command.HasValue())
                return Core::Unexpected(command.Error());
            const std::string said = std::format("{} {}", command.Value(), move.name);
            if (auto spoken = Chat::SayInTheChat(*context.chat, said); !spoken.HasValue())
                return spoken;
            CloseTheWindow(world);
            // 0x448f34..0x448f6e: the bottom row no longer sees the button.
            return {};
        }
        rowTop += rowHeight;
        ++index;
    }
    // 0x448f43..0x448f81: the bottom row.
    if (mouseOn("cerrar", -1, bottom - rowHeight - 6) && world.Mouse().leftHeld)
        CloseTheWindow(world);
    return {};
}

Render::PackedColor MoveColorOf(std::string_view kind)
{
    if (kind == "titulo-mover")
        return TitleColor;
    if (kind == "columna")
        return ColumnColor;
    if (kind == "denegado")
        return DeniedColor;
    return kind == "falta" ? MissingColor : AllowedColor;
}

Core::Expected<MoveWindowView, std::string>
FillTheMoveWindow(Ui::GameHudContext& context, const Tables::TablesState& tables, const Ui::DialogZones* zones)
{
    auto texts = TheWindowTexts(context.texts);
    if (!texts.HasValue())
        return Core::Unexpected(std::move(texts).Error());
    MoveWindowView view = PlacesOf(context, tables.moves.size());
    view.openings = context.world.Panels().moveOpenings;
    Kernel::HudState& hud = context.hud;
    // 0x449126..0x4491bc: the title in bold and the columns in the normal font, with no background.
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors = Render::Text::TextColors{};
    view.title = FillTheText(context, "titulo-mover", texts.Value().title);
    hud.dcFont = Render::Text::FontKind::Normal;
    view.nameColumn = FillTheText(context, "columna", texts.Value().nameColumn);
    view.levelColumn = FillTheText(context, "columna", texts.Value().levelColumn);
    view.zenColumn = FillTheText(context, "columna", texts.Value().zenColumn);
    hud.textColors.background = Render::PackedColor{};
    std::int32_t y = view.firstRowY;
    for (const Tables::MoveRequirement& move : tables.moves)
    {
        view.rows.push_back(FillTheDestination(context, view, zones, static_cast<int>(view.rows.size()), y, move));
        y += view.rowHeight;
    }
    // 0x4496e9..0x44970b.
    view.close = FillTheText(context, "permitido", texts.Value().close);
    return view;
}

Core::Expected<void, std::string> ShowTheMoveWindow(Ui::GameHudContext& context, const Tables::TablesState& tables,
                                                    const MovePorts* ports)
{
    auto view = FillTheMoveWindow(context, tables, ports != nullptr ? ports->zones : nullptr);
    if (!view.HasValue())
        return Core::Unexpected(std::move(view).Error());
    if (ports != nullptr && ports->show)
    {
        ports->show(view.Value());
        Dialogs::LeaveTheBatchAsTheMoveView(context.sprites);
        return {};
    }
    Dialogs::DrawTheMoveView(context, view.Value());
    return {};
}
} // namespace Client::Hud
