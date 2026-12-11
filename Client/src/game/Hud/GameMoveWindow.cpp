#include "Hud/GameMoveWindow.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/CharacterClass.h"
#include "Tables/MoveRequirements.h"
#include "Models/LogicalAccess.h"
#include "Render/ScreenLayout.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Kernel/ActorState.h"
#include "Chat/GameChat.h"
#include "Tables/TablesState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/UiCanvas.h"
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
constexpr std::int32_t TitleY = 5;
constexpr std::int32_t ColumnY = 0x19;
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
constexpr Render::Color Shade{0.0f, 0.0f, 0.0f, 0.8f};
constexpr Render::Color CloseBar{0.6f, 0.0f, 0.0f, 1.0f};
constexpr Render::Color Highlight{0.8f, 0.8f, 0.1f, 0.6f};
constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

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
    const Core::PixelSize screen = layout.SwitchScreen();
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
    return static_cast<std::int32_t>(Render::ReferenceFromPixelsX(step, layout.CanvasArea()));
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

// One destination's row.
void DrawTheDestination(Ui::GameHudContext& context, const MoveColumns& columns, std::int32_t rowHeight, std::int32_t y,
                        const Tables::MoveRequirement& move)
{
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::HudState& hud = context.hud;
    Kernel::WorldState& world = context.world;
    const Core::PixelSize screen = sprites.Screen();
    const auto barWidth = static_cast<float>(columns.width - 5);
    const auto rowSize = static_cast<float>(rowHeight);
    const std::int32_t mouseX = context.mouse.x;
    const std::int32_t mouseY = context.mouse.y;
    const MoveCheck check = CheckTheMove(world, context.ownRecordDepth, context.random, move);
    // 0x44955b..0x4495ef: the highlight under the mouse, if it passes and nobody grabbed the mouse (0x5762eb4).
    const bool hovered = mouseX >= 3 && mouseX < columns.width - 2 && mouseY >= y - 1 && mouseY < rowHeight - 1 + y;
    if (hovered && check.allowed && world.GameUi().capture == 0)
    {
        sprites.SetColor(Highlight);
        Ui::WindowDrawing::OrderedColorQuad(sprites, 3.0f, static_cast<float>(y - 1), barWidth, rowSize);
        sprites.SetColor(White);
        sprites.SetBlend(Render::BlendMode::Alpha);
    }
    // 0x4495f2..0x4496c6: the name, the level and the zen, each in its color.
    const Render::PackedColor allowedColor = check.allowed ? AllowedColor : DeniedColor;
    hud.textColors.text = allowedColor;
    Ui::DrawHudCentered(context.text, screen, hud, columns.name, y, move.name);
    hud.textColors.text = check.levelOk ? allowedColor : MissingColor;
    Ui::DrawHudCentered(context.text, screen, hud, columns.level, y, DecimalOf(check.level));
    hud.textColors.text = check.zenOk ? allowedColor : MissingColor;
    Ui::DrawHudCentered(context.text, screen, hud, columns.zen, y, DecimalOf(static_cast<std::int32_t>(move.zen)));
}
} // namespace

Core::Expected<void, std::string> StepTheMoveWindow(const Ui::GameUiContext& context, const Tables::TablesState& tables)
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
    std::int32_t rowTop = rowHeight + FirstRowTop;
    for (const Tables::MoveRequirement& move : tables.moves)
    {
        const MoveCheck check = CheckTheMove(world, world.OwnRecordDepth(), context.random, move);
        // 0x44876c..0x4487a9.
        if (check.allowed && x >= 3 && x < columns.width - 2 && y >= rowTop && y < rowTop + rowHeight &&
            world.Mouse().leftHeld)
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
    }
    // 0x448f43..0x448f81: the bottom row.
    if (x >= 3 && x < columns.width - 2 && y >= bottom - rowHeight - 6 && y < bottom - 6 && world.Mouse().leftHeld)
        CloseTheWindow(world);
    return {};
}

Core::Expected<void, std::string> DrawTheMoveWindow(Ui::GameHudContext& context, const Tables::TablesState& tables)
{
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::HudState& hud = context.hud;
    const Core::PixelSize screen = sprites.Screen();
    auto texts = TheWindowTexts(context.texts);
    if (!texts.HasValue())
        return Core::Unexpected(std::move(texts).Error());
    // 0x448fa3.
    sprites.SetBlend(Render::BlendMode::Alpha);
    const Render::ScreenLayout layout = Render::ScreenLayout::For(sprites.PixelScreen());
    const MoveColumns columns = ColumnsOf(layout);
    const std::int32_t row = RowOf(layout);
    const std::int32_t rowHeight = row + 2;
    const auto count = static_cast<std::int32_t>(tables.moves.size());
    const std::int32_t height = count * rowHeight + ExtraHeight;
    const std::int32_t closeTop = height - rowHeight;
    const auto barWidth = static_cast<float>(columns.width - 5);
    const auto rowSize = static_cast<float>(rowHeight);
    // 0x44906e..0x449121: the background, the red bottom row and the blend again (with the texture).
    sprites.SetColor(Shade);
    Ui::WindowDrawing::OrderedColorQuad(sprites, 1.0f, 1.0f, static_cast<float>(columns.width),
                                        static_cast<float>(height));
    sprites.SetColor(CloseBar);
    Ui::WindowDrawing::OrderedColorQuad(sprites, 3.0f, static_cast<float>(closeTop - 6), barWidth, rowSize);
    sprites.SetColor(White);
    sprites.SetBlend(Render::BlendMode::Alpha);
    // 0x449126..0x4491bc: the title in bold and the columns in the normal font, with no background.
    const std::int32_t middle = columns.width / 2;
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors = Render::Text::TextColors{.text = TitleColor};
    Ui::DrawHudCentered(context.text, screen, hud, middle, TitleY, texts.Value().title);
    hud.dcFont = Render::Text::FontKind::Normal;
    hud.textColors.text = ColumnColor;
    Ui::DrawHudCentered(context.text, screen, hud, columns.name, ColumnY, texts.Value().nameColumn);
    Ui::DrawHudCentered(context.text, screen, hud, columns.level, ColumnY, texts.Value().levelColumn);
    Ui::DrawHudCentered(context.text, screen, hud, columns.zen, ColumnY, texts.Value().zenColumn);
    hud.textColors.background = Render::PackedColor{};
    std::int32_t y = rowHeight + FirstRowText;
    for (const Tables::MoveRequirement& move : tables.moves)
    {
        DrawTheDestination(context, columns, rowHeight, y, move);
        y += rowHeight;
    }
    // 0x4496e9..0x44970b.
    hud.textColors.text = AllowedColor;
    Ui::DrawHudCentered(context.text, screen, hud, middle, closeTop - 5, texts.Value().close);
    sprites.SetBlend(Render::BlendMode::Opaque);
    return {};
}
} // namespace Client::Hud
