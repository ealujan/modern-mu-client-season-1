#include "Hud/GameHud.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Math/RoundedMath.h"
#include "Render/PackedColor.h"
#include "Render/ReferenceScreen.h"
#include "Hud/MapBanner.h"
#include "CastleSiege/SiegeBattleUi.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Hud/BarView.h"
#include "Hud/FriendIconsPorts.h"
#include "Hud/HeroNoticesBatch.h"
#include "Hud/HeroNoticesView.h"
#include "Hud/ModuleStates.h"
#include "Tables/ItemRecord.h"
#include "Tables/ModelSlot.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Models/LogicalAccess.h"
#include "Render/OriginalQuad.h"
#include "Render/OriginalSkewedQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Kernel/ActorState.h"
#include "Chat/BubblesView.h"
#include "Chat/ChatBubbleDraw.h"
#include "Ui/GameCursor.h"
#include "CastleSiege/CastleWindows.h"
#include "Events/Crywolf/CrywolfInterfaceDrawing.h"
#include "Events/EventMapObject.h"
#include "Events/EventChipWindow.h"
#include "Events/EventDrawing.h"
#include "Events/EventNpcWindows.h"
#include "Events/In/EventPackets.h"
#include "Hud/GameCharacterHud.h"
#include "Hud/GameCommandsWindow.h"
#include "Tooltips/GameHelps.h"
#include "ChaosMix/ChaosBoxDrawing.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameMoveWindow.h"
#include "Combat/Attackable.h"
#include "Party/GamePartyWindow.h"
#include "Party/PartyView.h"
#include "Social/SocialState.h"
#include "Pets/GamePetWindow.h"
#include "Social/GameSocialDrawing.h"
#include "Tooltips/TooltipBox.h"
#include "Tooltips/SkillTooltip.h"
#include "Hud/HealthBars.h"
#include "Items/HudItems.h"
#include "Npc/NpcWindowDrawing.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WindowLayouts.h"
#include "PetTrainer/PetTrainerDrawing.h"
#include "Guild/GuildWindow.h"
#include "Guild/SecondGuildWindow.h"
#include "Quests/QuestWindow.h"
#include "PersonalShop/ShopSigns.h"
#include "PersonalShop/ShopSignsView.h"
#include "Tooltips/TooltipLines.h"
#include "Items/UiItemDrawing.h"
#include "Ui/BarDragons.h"
#include "Warehouse/WarehouseKeypad.h"
#include "Guild/GuildDrawing.h"
#include "Kernel/WorldObject.h"
#include "Kernel/WorldState.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldObjectPicking.h"
#include "CastleSiege/CastleBattleState.h"
#include "Ui/ChatInput.h"
#include "Ui/SlidesView.h"
#include "Ui/EditView.h"
#include "Ui/OldWindowBase.h"
#include "Ui/Dialogs.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/ChatLog.h"
#include "Chat/ChatLogDraw.h"
#include "Chat/ChatViews.h"
#include "Ui/GameText.h"
#include "Ui/TooltipView.h"
#include "Ui/HudPrimitives.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/LetterWindowsDraw.h"
#include "Ui/MessageArea.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SlideBanner.h"
#include "Ui/UiCanvas.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Chat/ChatRuntime.h"
#include "Ui/GameUiState.h"
#include "Ui/KitColors.h"
#include "Movement/GameMovementState.h"
#include "Events/EventsState.h"
#include "Kernel/TradeState.h"
#include "Kernel/PersonalShopState.h"
#include "Tables/TextIndex.h"
#include "Tables/ItemCode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Hud
{
namespace
{
namespace Codes = Tables::ItemCodes;
namespace ItemModels = Tables::ItemModels;

using Render::BlendMode;
using Render::Canvas;
using Render::Color;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};

// Text.bmd texts by index: (the address − 0x76bd1dc) / 300.
using Maps::CastleSiegeMap;
using Maps::CrywolfMap;
using Maps::FirstChaosCastleMap;
using Maps::LastChaosCastleMap;
using Maps::TarkanMap;
constexpr std::size_t ExperienceHelpText = Tables::Texts::ExperienceText;
constexpr std::size_t AgHelpText = 214;
constexpr std::size_t ArrowsText = 351;
constexpr std::size_t BoltsText = 352;
constexpr std::size_t DinorantText = 354;
constexpr std::size_t UniriaText = 355;
constexpr std::size_t SummonText = 356;
constexpr std::size_t LifeHelpText = Tables::Texts::LifeAndMaximumText;
constexpr std::size_t ManaHelpText = Tables::Texts::ManaAndMaximumText;
constexpr std::size_t PartyHelpText = 361;
constexpr std::size_t CharacterHelpText = 362;
constexpr std::size_t InventoryHelpText = 363;
constexpr std::size_t GuildHelpText = 364;
constexpr std::size_t CommandsHelpText = 939;
constexpr std::size_t DarkHorseText = Tables::Texts::DarkHorseText;
constexpr std::size_t FenrirText = 1916;

// The pets' models: the Item.bmd type + 0x212.
constexpr Tables::ModelSlot UniriaModel = Tables::ItemModels::HornOfUnilia;
constexpr Tables::ModelSlot DinorantModel = Tables::ItemModels::HornOfDinorant;
constexpr Tables::ModelSlot DarkHorseModel = Tables::ItemModels::DarkHorse;
constexpr Tables::ModelSlot FenrirModel = Tables::ItemModels::HornOfDoom;

// 0x5ab810
constexpr Tables::ItemCode ArrowsType = Codes::Arrow;
constexpr Tables::ItemCode BoltsType = Codes::Bolt;
constexpr std::size_t HelperSlot = 8;

// 0x42a735: the status help's y.
constexpr int StatusHelpTop = 0x1d;
// 0x5ab810: the arrows' texts' y.
constexpr int AmmoTop = 4;
// The height 0x5a5860 gets for the skill icons, on the bar, in the list and for the raven's orders.
constexpr float SkillIconHeight = 36.0f;

// 0x5a736b..0x5a7452: the macro brake's text (0x6c9310), which the fill measures (its document draws it).
constexpr std::string_view MacroTimeText = "Macro Time";
// 0x5aa9a0: the whisper names of the other places, every 15 from (0x178, 0x1a6).
constexpr int WhisperNamesTop = 0x1a6;
constexpr int WhisperNamesStep = 0xf;

using Math::F32;
using Math::Truncate;

struct Frame
{
    Ui::GameHudContext& context;
    const ModuleStates& states;
    Kernel::OwnCharacterRecord& own;
    Kernel::ActorState& hero;
    Ui::PanelRegistry& panels;
    // What stages 6 to 10 fill in turn.
    HeroNoticesView notices{};
};

// An access to the own record ([0x7681eb4]): opens without spending and, if it leaves it at 0, closes with 3848
// rand().
Models::LogicalAccess OwnAccess(const Frame& frame)
{
    return Models::LogicalAccess(frame.context.ownRecordDepth, frame.context.random, Models::OwnRecordCloseRandoms);
}

// An access to Skill.bmd entry `skill` (0x76bd1d8 + 0x3c · skill): 60 rand() when closing it at 0 (0x40f600).
Models::LogicalAccess SkillAccess(const Frame& frame, std::uint32_t skill)
{
    return Models::LogicalAccess(frame.context.world.SkillDepths()[skill], frame.context.random,
                                 static_cast<std::uint16_t>(Tables::SkillRecordSize));
}

Core::Expected<std::string_view, std::string> TextOf(const Frame& frame, std::size_t index, std::string_view where)
{
    return Ui::TextOrError(frame.context.texts, index, where);
}

Core::Expected<std::span<const std::byte, Tables::SkillRecordSize>, std::string>
SkillRecordOf(const Frame& frame, std::uint32_t skill, std::string_view where)
{
    if (frame.context.skills == nullptr)
        return Core::Unexpected(std::format("{}: sin Skill.bmd", where));
    const auto record = frame.context.skills->Record(skill);
    if (!record)
        return Core::Unexpected(std::format("{}: Skill.bmd no tiene la skill {}", where, skill));
    return *record;
}

Core::Expected<Tables::ItemRecord, std::string> ItemRecordOf(const Frame& frame, Tables::ItemCode type,
                                                             std::string_view where)
{
    if (frame.context.items == nullptr)
        return Core::Unexpected(std::format("{}: sin Item.bmd", where));
    const std::int32_t row = Number(type);
    const auto record =
        row < 0 ? std::nullopt : Tables::ItemRecordAt(*frame.context.items, static_cast<std::size_t>(row));
    if (!record)
        return Core::Unexpected(std::format("{}: Item.bmd no tiene el tipo {}", where, row));
    return *record;
}

std::uint8_t ByteAt(std::span<const std::byte, Tables::SkillRecordSize> record, std::size_t at)
{
    return std::to_integer<std::uint8_t>(record[at]);
}

std::uint32_t LittleEndianAt(std::span<const std::byte, Tables::SkillRecordSize> record, std::size_t at,
                             std::size_t bytes)
{
    std::uint32_t value = 0;
    for (std::size_t i = bytes; i-- > 0;)
        value = (value << 8u) | ByteAt(record, at + i);
    return value;
}

// 0x465950 with the normal font (0x5763554) and the colors of 0x6c8e5c and 0x6c8e64: mode 1, which starts at x.
void DrawHudText(Frame& frame, int x, int y, std::string_view text)
{
    const Render::Text::TextStyle style{.font = Render::Text::FontKind::Normal, .colors = frame.context.hud.textColors};
    frame.context.text.Draw(x, y, text, style);
}

// 0x554340 leaves the text white on a transparent background (0x6c8e5c at −1 and 0x6c8e64 at 0).
void DrawHelp(Frame& frame, int x, int y, std::string_view help)
{
    Ui::DrawHelp(frame.context.sprites, frame.context.text, x, y, help);
    frame.context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
}

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0): scaled in size and position, without alpha.
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
          float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// 0x65dd70: 0x65dcd0 runs the fade with timeGetTime() and, if the banner has not gone out, 0x620a00(1), glColor4f(1,
// 1, 1, alpha), 0x621b60(0x66a, x, y, 166, 90, 0, 0, 0.6484375, 0.703125, 0, 0, 0) without scaling size or position
// (MapBannerQuadOf), glColor4f(1, 1, 1, 1) and 0x620980.
void DrawTheMapBanner(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    MapBanner& banner = context.hud.mapBanner;
    StepTheMapBanner(banner, context.tickCount, context.world.Time());
    if (banner.state == MapBannerState::Off)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(Color{1.0f, 1.0f, 1.0f, banner.alpha});
    const Core::PixelSize screen = sprites.Screen();
    const MapBannerQuad at = MapBannerQuadOf(frame.panels.WorldWidth(), Render::RatioX(screen), Render::RatioY(screen));
    sprites.Quad(Render::OriginalQuad{.slot = Render::TextureSlot{MapBannerSlot},
                                      .x = at.x,
                                      .y = at.y,
                                      .width = MapBannerWidth,
                                      .height = MapBannerHeight,
                                      .u = 0.0f,
                                      .v = 0.0f,
                                      .du = MapBannerDu,
                                      .dv = MapBannerDv,
                                      .scaleSize = false,
                                      .scalePosition = false,
                                      .alpha = 0.0f});
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
}

// 0x5ab810's x offset of the ammo count by 0x5763338, the registry's resolution (0 to 4: 640, 800, 1024, 1280 and 1600
// wide): 0x5a, 0x4b, 0x41, 0x3a and 10. MuRet does not read the registry (08, P-C62): it lays the count out for the
// largest of the four design widths not above the screen's, at that width's pixel size, as the /move window (Q-C1842).
// 1600's 10 went with its letters of height -1 (Q-C59) and cuts MuRet's at the right edge (Q-C1843).
int AmmoCountOffset(Core::PixelSize screen)
{
    constexpr std::array<int, Render::DesignWidths.size()> Offsets{0x5a, 0x4b, 0x41, 0x3a};
    const int design = Render::DesignWidthFor(screen.width);
    const auto index =
        static_cast<std::size_t>(std::ranges::find(Render::DesignWidths, design) - Render::DesignWidths.begin());
    return Render::AtPixelSizeOf(Offsets[index], design, screen);
}

// ---------------------------------------------------------------------------------------------------------------
// 1. The sands (0x5a7520).

// 0x622000(slot, 0, 0, 640, 435, ((int) T % 100000) · speed, 0, du, dv): fild of the remainder times the speed in
// float, stored in float.
void DrawSand(Frame& frame, std::uint16_t slot, float speed, float du, float dv)
{
    const std::int32_t remainder = Truncate(frame.context.worldClock) % 100000;
    frame.context.sprites.SkewedQuad(
        Render::OriginalSkewedQuad{.slot = Render::TextureSlot{slot},
                                   .x = 0.0f,
                                   .y = 0.0f,
                                   .width = 640.0f,
                                   .height = 435.0f,
                                   .u = F32(static_cast<double>(remainder) * static_cast<double>(speed)),
                                   .v = 0.0f,
                                   .du = du,
                                   .dv = dv});
}

constexpr std::uint16_t SlowSand = 0x5c2;
constexpr std::uint16_t FastSand = 0x5c3;

// 0x435930 and 0x42b100: the Crywolf and siege smoke, with its color: first the fast one with the normal blend and
// then the slow one, additive.
void DrawSmoke(Frame& frame, Color color)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(color);
    DrawSand(frame, FastSand, 0.0005f, 3.0f, 2.0f);
    sprites.SetBlend(BlendMode::Additive);
    DrawSand(frame, SlowSand, 0.0002f, 0.3f, 0.3f);
}

void DrawTheSands(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    const Maps::MapId map = frame.context.world.CurrentMap();
    if (map == TarkanMap)
    {
        // 0x5a7539..0x5a7604: the white with alpha 0.5 of the normal blend draws nothing; the additive blend draws
        // both.
        sprites.SetBlend(BlendMode::Alpha);
        sprites.SetColor(Color{1.0f, 1.0f, 1.0f, 0.5f});
        sprites.SetBlend(BlendMode::Additive);
        sprites.SetColor(Color{0.3f, 0.3f, 0.25f, 1.0f});
        DrawSand(frame, SlowSand, 0.0002f, 0.3f, 0.3f);
        DrawSand(frame, FastSand, 0.001f, 3.0f, 2.0f);
    }
    else if (map == CrywolfMap)
    {
        // 0x5a760e: only once per 0x576353c, which turns it off.
        if (frame.context.crywolfSandOverlay == 1)
        {
            DrawSmoke(frame, Color{0.4f, 0.4f, 0.45f, 1.0f});
            frame.context.crywolfSandOverlay = 0;
        }
    }
    else if (map == CastleSiegeMap && frame.context.world.CastleFlags().siegeActive)
    {
        // 0x42b100, with 0x4294b0.
        DrawSmoke(frame, Color{0.3f, 0.3f, 0.25f, 1.0f});
    }
    sprites.SetColor(White);
}

// ---------------------------------------------------------------------------------------------------------------
// 6. The status icons (0x42a660 and 0x5a63d0).

// 0x5a63d0(icon, x, y, w, h): the icon in its 8-column atlas of 32 × 36 texels: those above 0xca in StatusIcon
// (0x68e), 0x78 to 0x7c in command (300), above 0x38 in Skill2 (299) and the rest in Skill (0x12a), from 1.
StatusIconView ViewOfStatusIcon(std::int32_t icon, int left)
{
    const char* atlas = SkillAtlas;
    std::int32_t index = icon - 1;
    if (icon > 0xca)
    {
        atlas = StatusAtlas;
        index = icon - 0xcb;
    }
    else if (icon >= 0x78 && icon <= 0x7c)
    {
        atlas = CommandAtlas;
        index = icon - 0x78;
    }
    else if (icon > 0x38)
    {
        atlas = Skill2Atlas;
        index = icon - 0x39;
    }
    return StatusIconView{.left = left, .atlas = atlas, .cell = index, .hovered = false};
}

// 0x5a6600(x, y, icon), from 0x42a735 with the mouse over the icon: its help in the tooltip box (0x5af090, with mode
// 2 and the frame). With the own record open around it, the name of Skill.bmd entry `icon` (0x551c70, with the
// entry's access: 60 rand() when closing it at 0) goes in blue and bold on line 1, between two "\n", and the icon's
// text (the table at 0x5a69fc), in white on line 3; 0xcc has three, lines 3 to 5. It does not clear the lines: an
// icon without text leaves the line 3 that was there, and 0xcc, the colors and bolds of lines 3 and 4 (Q-C597). The
// fill writes the lines and gives their count; the box is drawn with it.
Core::Expected<std::int32_t, std::string> WriteTheStatusHelp(Frame& frame, std::int32_t icon)
{
    struct HelpText
    {
        std::int32_t icon = 0;
        std::size_t text = 0;
    };
    constexpr std::array<HelpText, 6> Texts{
        {{0x40, 1466}, {0x43, 1468}, {0x45, 1469}, {0x46, 1470}, {0x4b, 1467}, {0xcb, 1471}}};
    // 0x5a6855..0x5a6888: the three of 0xcc.
    constexpr std::int32_t ThreeLinesIcon = 0xcc;
    constexpr std::array<std::size_t, 3> ThreeLines{1638, 1639, 1472};
    Tooltips::TooltipLines& lines = frame.context.hud.tooltip;
    std::size_t last = 3;
    {
        const auto own = OwnAccess(frame);
        const auto skill = static_cast<std::uint32_t>(icon);
        auto record = SkillRecordOf(frame, skill, "0x551c70");
        if (!record.HasValue())
            return Core::Unexpected(record.Error());
        std::string name;
        {
            const auto entry = SkillAccess(frame, skill);
            name = Tables::RecordName(record.Value()); // 0x551e0c
        }
        lines.text[0] = "\n";
        lines.text[1] = Crt::Sprintf("%s", std::string_view(name));
        lines.colors[1] = Tooltips::TooltipOption;
        lines.bold[1] = 1;
        lines.text[2] = "\n";
        const auto write = [&](std::size_t line, std::size_t index) -> Core::Expected<void, std::string>
        {
            const auto text = TextOf(frame, index, "0x5a6888");
            if (!text.HasValue())
                return Core::Unexpected(text.Error());
            lines.text[line] = Crt::Sprintf(text.Value());
            return {};
        };
        if (icon == ThreeLinesIcon)
        {
            for (std::size_t i = 0; i < ThreeLines.size(); ++i)
            {
                if (auto written = write(3 + i, ThreeLines[i]); !written.HasValue())
                    return Core::Unexpected(std::move(written).Error());
            }
            last = 5;
        }
        for (const HelpText& help : Texts)
        {
            if (help.icon != icon)
                continue;
            if (auto written = write(3, help.text); !written.HasValue())
                return Core::Unexpected(std::move(written).Error());
        }
        lines.colors[last] = Tooltips::TooltipWhite;
        lines.bold[last] = 0;
        lines.text[last + 1] = "\n";
    }
    return static_cast<std::int32_t>(last + 2);
}

// 0x42a735: the mouse strictly inside the icon's box, the document's of `slot` or, before it has one, the original's.
bool IsOverTheIcon(const Frame& frame, int slot, int left)
{
    const HeroNoticesPorts* ports = frame.states.heroNotices;
    std::optional<StatusIconBox> box;
    if (ports != nullptr && ports->iconBox)
        box = ports->iconBox(slot);
    const StatusIconBox at = box.value_or(StatusIconBox{
        .left = static_cast<float>(left), .top = 1.0f, .right = static_cast<float>(left + 20), .bottom = 25.0f});
    const auto x = static_cast<float>(frame.context.mouse.x);
    const auto y = static_cast<float>(frame.context.mouse.y);
    return at.left < x && x < at.right && at.top < y && y < at.bottom;
}

Core::Expected<void, std::string> FillTheStatusIcons(Frame& frame)
{
    HeroNoticesView& view = frame.notices;
    struct StatusIcon
    {
        std::uint32_t bit = 0;
        std::int32_t icon = 0;
    };
    constexpr std::array<StatusIcon, 8> Icons{{{0x200, 0x4b},
                                               {0x400, 0x35},
                                               {0x800, 0x40},
                                               {0x1000, 0x43},
                                               {0x2000, 0x45},
                                               {0x4000, 0x46},
                                               {0x8000, 0xcb},
                                               {0x10000, 0xcc}}};
    std::uint8_t shown = 0;
    for (const StatusIcon& icon : Icons)
    {
        if ((frame.hero.flags78 & icon.bit) != icon.bit)
            continue;
        const int x = shown * 25 + 180;
        StatusIconView& drawn = view.icons.emplace_back(ViewOfStatusIcon(icon.icon, x));
        if (IsOverTheIcon(frame, shown, x))
        {
            auto lines = WriteTheStatusHelp(frame, icon.icon);
            if (!lines.HasValue())
                return Core::Unexpected(std::move(lines).Error());
            drawn.hovered = true;
            view.help = StatusHelpView{.x = x + 10, .y = StatusHelpTop, .lines = lines.Value()};
        }
        shown = static_cast<std::uint8_t>(shown + 1);
    }
    return {};
}

// The help box of the hovered icon (0x5af090, with mode 2 and the frame).
Core::Expected<void, std::string> DrawTheStatusHelp(Frame& frame)
{
    const std::optional<StatusHelpView>& help = frame.notices.help;
    if (!help)
        return {};
    return Tooltips::PutTheTooltip(frame.context, {.source = Ui::TooltipSource::Status,
                                                   .x = help->x,
                                                   .y = help->y,
                                                   .count = help->lines,
                                                   .anchor = {.x = help->x, .top = help->y, .bottom = help->y}});
}

// The stage's point: the layer's document, if the scene has them, and the batch as the original left it here.
void ShowTheNotices(Frame& frame, HeroNoticeLayer layer)
{
    const HeroNoticesPorts* ports = frame.states.heroNotices;
    if (ports != nullptr && ports->show)
        ports->show(layer, frame.notices);
    LeaveTheNoticesBatch(layer, frame.notices, frame.context.sprites);
}

// 6. The icons with their view, and then the hovered one's help, over the icons' document, which it does not overlap.
Core::Expected<void, std::string> DrawTheStatusIcons(Frame& frame)
{
    if (auto filled = FillTheStatusIcons(frame); !filled.HasValue())
        return filled;
    ShowTheNotices(frame, HeroNoticeLayer::Icons);
    return DrawTheStatusHelp(frame);
}

// ---------------------------------------------------------------------------------------------------------------
// 7. The arrows and the bolts (0x5ab810).

// What the party leaves on the right: with someone in the party, 10 with its window open or 60.
float PartyOffset(Frame& frame)
{
    if (frame.context.hud.partyCount <= 0)
        return 0.0f;
    return frame.panels.IsOpen(Ui::PartyPanel) ? 10.0f : 60.0f;
}

// An arrows text's size in 0x77f31b8 and 0x77f31bc (GetTextExtentPoint scaled to 640 × 480 with _ftol). An empty
// text is neither drawn nor measured.
void MeasureTheHudText(Frame& frame, std::string_view text)
{
    if (text.empty())
        return;
    const Render::Text::TextExtent extent = frame.context.text.Measure(Render::Text::FontKind::Normal, text);
    frame.context.hud.arrowsTextWidth = Render::Text::DesignX(extent.width, frame.context.sprites.Screen());
    frame.context.hud.arrowsTextHeight = Render::Text::DesignY(extent.height, frame.context.sprites.Screen());
}

InheritedColours ColoursSoFar(const Frame& frame)
{
    const Render::Text::TextColors& colors = frame.context.hud.textColors;
    return InheritedColours{.text = Render::BitsOf(colors.text), .background = Render::BitsOf(colors.background)};
}

// 10. 0x5a736b..0x5a7452: with the macro brake (0x77f3b74), "Macro Time" centered on the world width (0x5bb8d0, with
// its queries) and the bar (0x5a6af0) with the brake / 2, in green and inside the screen. The text leaves its size
// in 0x77f31b8 and 0x77f31bc.
void FillTheMacroTime(Frame& frame)
{
    const std::int32_t time = frame.context.hud.macroTime;
    if (time <= 0)
        return;
    const std::int32_t worldWidth = frame.panels.WorldWidth();
    frame.notices.macro = MacroView{.shown = true,
                                    .left = F32((static_cast<double>(worldWidth) - 50.0) * 0.5),
                                    .fill = time * 50 / 100,
                                    .colours = ColoursSoFar(frame)};
    MeasureTheHudText(frame, MacroTimeText);
}

// 0x469350: both EDITs use the same vtable +0x14 (0x468320) as friends, letters and dialogs. Their views, in their
// order, without drawing them.
void FillTheChatEdit(Frame& frame, Ui::OldEdit& edit, bool focused, Ui::EditView& view)
{
    if (edit.base.state == Ui::HiddenWindow)
        return;
    Ui::GameHudContext& context = frame.context;
    view = Ui::ViewOfTheEdit(edit, focused,
                             Ui::OldWindowDrawContext{.sprites = context.sprites,
                                                      .text = context.text,
                                                      .dcFont = context.hud.dcFont,
                                                      .textColors = context.hud.textColors,
                                                      .arrowHeld = context.arrowHeld});
}

// 0x5aaa77 and 0x5aaa7f: the colours the input leaves for the whisper names.
constexpr Render::Text::TextColors WhisperNamesColors{.text = Render::PackedColor{0xffc8c8c8u},
                                                      .background = Render::PackedColor{0x64000000u}};

// The other places' whisper names, each leaving its size in 0x77f31b8 and 0x77f31bc, the empty ones too.
void FillTheWhisperNames(Frame& frame, Chat::ChatInputView& view)
{
    Ui::GameHudContext& context = frame.context;
    Kernel::HudState& hud = context.hud;
    const Ui::ChatInputState& input = context.world.ChatInput();
    hud.textColors = WhisperNamesColors;
    if (input.field % 2 != Ui::WhisperField)
        return;
    for (std::int32_t slot = 0; slot < static_cast<std::int32_t>(Ui::WhisperNameSlots); ++slot)
    {
        if (slot == input.whisperNameAt)
            continue;
        const std::string_view name = Ui::CStringOf(input.whisperNames[static_cast<std::size_t>(slot)]);
        view.whisperNames.emplace_back((slot - input.whisperNameAt) * WhisperNamesStep + WhisperNamesTop,
                                       Core::DecodeWindows1252(name));
        const Render::Text::TextExtent extent = context.text.Measure(Render::Text::FontKind::Normal, name);
        hud.arrowsTextWidth = Render::Text::DesignX(extent.width, context.sprites.Screen());
        hud.arrowsTextHeight = Render::Text::DesignY(extent.height, context.sprites.Screen());
    }
}

// 22. 0x5aa9a0: with the chat field open (or 0x77f3b69), the box without blend, the two EDITs (0x469350), with the
// whisper field chosen the names of the other places (each leaves its size in 0x77f31b8 and 0x77f31bc, the empty ones
// too), and with the whisper mode (F3) its indicator. The fill reads and writes what the original did, in its order;
// the input's document draws it.
Chat::ChatInputView FillTheChatInput(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    Chat::ChatInputView view;
    Ui::ChatInputState& input = context.world.ChatInput();
    context.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    context.hud.dcFont = Render::Text::FontKind::Normal;
    view.boxShown = context.world.GameUi().chatOpen || input.otherInput;
    if (!view.boxShown)
        return view;
    if (input.shown)
    {
        view.fieldsShown = true;
        FillTheChatEdit(frame, input.message, input.focus == Ui::ChatFocus::Message, view.message);
        FillTheChatEdit(frame, input.whisper, input.focus == Ui::ChatFocus::Whisper, view.whisper);
    }
    FillTheWhisperNames(frame, view);
    view.whisperMode = input.whisperMode;
    return view;
}

// The input at its point of the frame: the EDITs where its document puts them (from this draw on: the opening's own
// step read the original's boxes), then the document draws it.
void ShowTheChatInput(Frame& frame, const Chat::ChatViews& views)
{
    Ui::GameHudContext& context = frame.context;
    Chat::ChatRuntime& chat = frame.states.chat;
    if (views.input.boxShown && chat.ports.place)
    {
        const std::optional<Chat::ChatPlace> place = chat.ports.place(views, Chat::ChatLayer::Input);
        if (place)
            Ui::PlaceTheChatFields(context.world.ChatInput(), place->message, place->whisper);
    }
    Chat::LeaveTheInputBatch(views.input, context.sprites);
    if (chat.ports.show)
        chat.ports.show(Chat::ChatLayer::Input, views);
}

void DrawTheChatInput(Frame& frame)
{
    Chat::ChatViews views;
    views.input = FillTheChatInput(frame);
    ShowTheChatInput(frame, views);
}

Core::Expected<bool, std::string> FillTheArrows(Frame& frame)
{
    const float partyOffset = PartyOffset(frame);
    const int countOffset = AmmoCountOffset(
        Render::ScreenLayout::For(frame.context.sprites.PixelScreen()).SwitchScreen(Render::Canvas::Right));
    bool shown = false;
    const auto own = OwnAccess(frame);
    const std::span<const Kernel::ItemState, Kernel::InventoryCellCount> cells(frame.context.world.Inventory().cells);
    struct Ammo
    {
        std::size_t slot = 0;
        Tables::ItemCode type{};
        std::size_t text = 0;
        bool countsTheInventory = false;
    };
    // 0x5ab96c: the arrows in the right hand also show the inventory's; 0x5abab3: the bolts in the left, only with
    // their own (the inventory count runs anyway).
    constexpr std::array<Ammo, 2> Kinds{{{0, ArrowsType, ArrowsText, true}, {1, BoltsType, BoltsText, false}}};
    for (const Ammo& ammo : Kinds)
    {
        const Kernel::ItemState& item = frame.own.equipment[ammo.slot];
        if (Tables::ItemCode{item.id} != ammo.type)
            continue;
        const std::int32_t worldWidth = frame.panels.WorldWidth();
        const std::int32_t count = item.durability;
        const float x =
            F32(static_cast<double>(worldWidth) - static_cast<double>(partyOffset) - static_cast<double>(countOffset));
        // 0x557d80, with its own nested access to the record.
        std::int32_t total = 0;
        {
            const auto nested = OwnAccess(frame);
            total = Items::CountTheAmmo(frame.own.characterClass, frame.own.equipment[0].id, frame.own.equipment[1].id,
                                        cells);
        }
        if (count <= 0 && (!ammo.countsTheInventory || total <= 0))
            continue;
        auto format = TextOf(frame, ammo.text, "0x5ab9be");
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        const std::string first = std::to_string(count);
        const std::string second = std::to_string(total);
        const std::array<std::string_view, 2> arguments{first, second};
        const std::string text = Ui::PlaceArguments(format.Value(), arguments);
        frame.notices.ammo.push_back(
            AmmoView{.left = Truncate(x), .top = AmmoTop, .text = Core::DecodeWindows1252(text)});
        MeasureTheHudText(frame, text);
        shown = true;
    }
    return shown;
}

// ---------------------------------------------------------------------------------------------------------------
// 8. The helper and the summon (0x5ab210).

// The helper's name: its text, or its item's name.
Core::Expected<std::string, std::string> ThePetName(Frame& frame, Tables::ModelSlot pet)
{
    std::optional<std::size_t> text;
    if (pet == UniriaModel)
        text = UniriaText;
    else if (pet == DinorantModel)
        text = DinorantText;
    else if (pet == DarkHorseModel)
        text = DarkHorseText;
    else if (pet == FenrirModel)
        text = FenrirText;
    if (text)
    {
        auto found = TextOf(frame, *text, "0x5ab2f0");
        if (!found.HasValue())
            return Core::Unexpected(found.Error());
        return std::string(found.Value());
    }
    auto record = ItemRecordOf(frame, Tables::ItemCodeOfModel(pet), "0x5ab2f0");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    return Items::ItemRecordName(record.Value());
}

// The helper's name and gauge, and the row the durability warnings start on.
Core::Expected<std::int32_t, std::string> FillTheHelper(Frame& frame, bool arrowsShown)
{
    float partyOffset = 0.0f;
    std::int32_t top = 15;
    if (frame.context.hud.partyCount > 0 && !frame.panels.IsOpen(Ui::PartyPanel))
        partyOffset = 50.0f;
    const Tables::ModelSlot pet = Tables::SignedModelSlot(frame.hero.pet.model);
    if ((pet >= ItemModels::GuardianAngel && pet < ItemModels::DarkRaven) || pet == FenrirModel)
    {
        const std::int32_t worldWidth = frame.panels.WorldWidth();
        const float x = F32(static_cast<double>(worldWidth - 50) - static_cast<double>(partyOffset) - 15.0);
        const float y = arrowsShown ? 24.0f : 4.0f;
        std::uint32_t fill = 0;
        {
            const auto own = OwnAccess(frame);
            fill = (static_cast<std::uint32_t>(frame.own.equipment[HelperSlot].durability) * 50u) / 255u;
        }
        auto name = ThePetName(frame, pet);
        if (!name.HasValue())
            return Core::Unexpected(std::move(name).Error());
        frame.notices.helper = PetGaugeView{.shown = true,
                                            .end = Truncate(x) + 50,
                                            .top = Truncate(y),
                                            .text = Core::DecodeWindows1252(name.Value()),
                                            .gaugeLeft = x,
                                            .gaugeTop = F32(static_cast<double>(y) + 12.0),
                                            .fill = static_cast<int>(fill)};
        top = Truncate(y) + 0x17;
    }
    const std::int32_t summonLife = frame.context.hud.summonLife;
    if (summonLife != 0)
    {
        const std::int32_t worldWidth = frame.panels.WorldWidth();
        const float x = F32(static_cast<double>(worldWidth - 50) - 150.0);
        auto text = TextOf(frame, SummonText, "0x5ab5a6");
        if (!text.HasValue())
            return Core::Unexpected(text.Error());
        frame.notices.summon = PetGaugeView{.shown = true,
                                            .end = Truncate(x) + 50,
                                            .top = 4,
                                            .text = Core::DecodeWindows1252(text.Value()),
                                            .gaugeLeft = x,
                                            .gaugeTop = 16.0f,
                                            .fill = summonLife * 50 / 100};
    }
    return top;
}

// ---------------------------------------------------------------------------------------------------------------
// 9. The durability warnings (0x5aac20).

bool ShowsNoDurability(Tables::ItemCode type)
{
    return type == BoltsType || type == ArrowsType || (type >= Codes::GuardianAngel && type <= Codes::HornOfDinorant) ||
           type == Codes::HornOfDoom;
}

// The warning of `durability` out of `maximum`, with its colors; none above half.
std::optional<std::uint8_t> DurabilityWarning(Kernel::HudState& hud, std::uint8_t durability, std::uint16_t maximum)
{
    if (durability == 0)
    {
        hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                                  .background = Render::PackedColor{0x800a0affu}};
        return std::uint8_t{8};
    }
    // 0x5aaf6d..0x5aafce: fild of the maximum, stored in float, times 0.2, 0.3 and 0.5 in float, against the
    // durability in the x87.
    const auto current = static_cast<double>(durability);
    const auto limit = static_cast<double>(static_cast<float>(maximum));
    if (current <= limit * static_cast<double>(0.2f))
    {
        hud.textColors.text = Render::PackedColor{0xff0a0affu};
        return std::uint8_t{7};
    }
    if (current <= limit * static_cast<double>(0.3f))
    {
        hud.textColors.text = Render::PackedColor{0xff009cffu};
        return std::uint8_t{6};
    }
    if (current <= limit * static_cast<double>(0.5f))
    {
        hud.textColors.text = Render::PackedColor{0xff00e4ffu};
        return std::uint8_t{5};
    }
    return std::nullopt;
}

const char* KindOfTheWarning(std::uint8_t warning)
{
    if (warning == 8)
        return BrokenWarning;
    if (warning == 7)
        return NearlyBrokenWarning;
    return warning == 6 ? VeryWornWarning : WornWarning;
}

bool LacksTheRequirements(const Frame& frame, const Kernel::ItemState& item)
{
    return static_cast<std::uint16_t>(frame.own.agility * 2) < item.requiredAgility ||
           static_cast<std::uint16_t>(frame.own.energy * 2) < item.requiredEnergy ||
           static_cast<std::uint16_t>(frame.own.word2a + frame.own.strength) < item.requiredStrength;
}

Core::Expected<void, std::string> FillTheDurability(Frame& frame, std::int32_t top)
{
    if (frame.panels.IsOpen(Ui::TradePanel))
        return {};
    Kernel::HudState& hud = frame.context.hud;
    const float partyOffset = PartyOffset(frame);
    const std::int32_t worldWidth = frame.panels.WorldWidth();
    const float x = F32(static_cast<double>(worldWidth) - static_cast<double>(partyOffset));
    const auto y = static_cast<float>(top);
    float offset = 0.0f;
    DurabilityView& view = frame.notices.durability;
    view.shown = true;
    view.left = Truncate(x);
    for (std::size_t slot = 0; slot < Kernel::OwnEquipmentSlotCount; ++slot)
    {
        hud.textColors.background = Render::PackedColor{0x80000000u};
        const auto own = OwnAccess(frame);
        Kernel::ItemState& item = frame.own.equipment[slot];
        if (item.id == Kernel::EmptyOwnItemId)
            continue;
        const Tables::ItemCode type = Tables::SignedItemCode(item.id);
        std::optional<std::uint8_t> warning;
        if (!ShowsNoDurability(type))
        {
            auto record = ItemRecordOf(frame, type, "0x5aaf2a");
            if (!record.HasValue())
                return Core::Unexpected(record.Error());
            std::uint16_t maximum = Items::MaxDurability(item, record.Value(), LevelOf(item));
            if (Tables::ItemCode{item.id} == Codes::TransformationRing)
                maximum = 200;
            const std::uint8_t durability = item.durability;
            warning = DurabilityWarning(hud, durability, maximum);
            if (warning)
            {
                // 0x6c9304
                const std::string text =
                    std::format("{} ({}/{})", Items::ItemRecordName(record.Value()), durability, maximum);
                hud.durabilityWarning = 1;
                view.rows.push_back(DurabilityRowView{.top = Truncate(y) + Truncate(offset),
                                                      .text = Core::DecodeWindows1252(text),
                                                      .kind = KindOfTheWarning(*warning)});
                offset = static_cast<float>(Truncate(offset) + 12);
            }
        }
        // 0x5ab04e: without the requirements, warning 3, also on the arrows and the helpers.
        if (LacksTheRequirements(frame, item))
            warning = std::uint8_t{3};
        if (warning)
            item.warning = *warning;
    }
    hud.textColors.background = Render::PackedColor{0x80000000u};
    return {};
}

// ---------------------------------------------------------------------------------------------------------------
// 11. The event object ([0x723c60]): 0x40bab0 and its method +4.

// 0x40bafe and 0x40bb08: the countdown's colors (0x6c8e5c and 0x6c8e64), and 0x40bbd1: where 0x554180 writes it.
constexpr Render::PackedColor EventCountdownTextColor{0xffff8080u};
constexpr Render::PackedColor EventCountdownBackground = Ui::KitColors::HalfBlack;
constexpr int EventCountdownLeft = 10;
constexpr int EventCountdownTop = 0x174;

Core::Expected<void, std::string> DrawTheEventObject(Frame& frame)
{
    if (!frame.states.events.eventObject)
        return {};
    Events::EventMapObject& event = *frame.states.events.eventObject;
    // 0x40bab0: the 30-second countdown with +8 from 1 to 14 (GetTickCount against +0xc and the entry's texts).
    auto countdown = Events::In::EventCountdownText(event, frame.context.tickCount, frame.context.texts);
    if (!countdown.HasValue())
        return Core::Unexpected(std::move(countdown).Error());
    if (countdown.Value())
    {
        // 0x40baf2..0x40bbd8: 0x620980 and 0x620a00(0), the text in 0xffff8080 on 0x80000000 and 0x554180(10, 0x174).
        frame.context.sprites.SetBlend(BlendMode::Opaque);
        frame.context.sprites.SetBlend(BlendMode::Alpha);
        frame.context.hud.textColors =
            Render::Text::TextColors{.text = EventCountdownTextColor, .background = EventCountdownBackground};
        const Ui::HudCanvasScope left(frame.context, Canvas::Left);
        DrawHudText(frame, EventCountdownLeft, EventCountdownTop, *countdown.Value());
    }
    // Method +4: Blood Castle's (0x40c2d0), Chaos Castle's (0x405090) and Devil Square's (0x40bdb0), a ret. The 9B
    // writes the fields (CL9 milestone 11).
    return Events::DrawTheCastleTimeAndPoints(frame.context, event, frame.states.events);
}

// ---------------------------------------------------------------------------------------------------------------
// 18. The windows (0x5f7440).

Core::Expected<void, std::string> DrawTheWindows(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    frame.context.hud.textColors.text = Render::PackedColor{0xffff8080u};
    return frame.panels.DrawTheWindows(frame.context);
}

// ---------------------------------------------------------------------------------------------------------------
// 20. The bottom bar (0x5a9290).

// What 0x5a9290 reads: whether its dragons are drawn and the own record it opens and closes. It turns the durability
// warning off and leaves white on black.
void FillTheBottomBar(Frame& frame, BarView& bar)
{
    frame.context.hud.durabilityWarning = 0;
    frame.context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu},
                                                            .background = Render::PackedColor{0xff000000u}};
    bar.dragons = BarDragonsShown(Render::ScreenLayout::For(frame.context.sprites.PixelScreen()),
                                  frame.context.world.GameUi().barDragons);
    {
        // 0x5a93b5..0x5a9455: opens and closes the own record without reading anything that changes the drawing.
        const auto own = OwnAccess(frame);
    }
}

// A help the mouse is over, as the game composes it, in UTF-8 for the bar's view. 0x554340 leaves the text white
// (0x6c8e5c at −1).
void ShowTheHelp(Frame& frame, BarHelp& help, std::string_view text)
{
    help.shown = true;
    help.text = Core::DecodeWindows1252(text);
    frame.context.hud.textColors = Render::Text::TextColors{.text = Render::PackedColor{0xffffffffu}};
}

Core::Expected<void, std::string> HelpWithText(Frame& frame, BarHelp& help, std::size_t index, std::string_view where)
{
    auto text = TextOf(frame, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    ShowTheHelp(frame, help, text.Value());
    return {};
}

Core::Expected<void, std::string> HelpWithValues(Frame& frame, BarHelp& help, std::size_t index, std::uint32_t first,
                                                 std::uint32_t second, std::string_view where)
{
    auto format = TextOf(frame, index, where);
    if (!format.HasValue())
        return Core::Unexpected(format.Error());
    const std::string one = std::to_string(first);
    const std::string two = std::to_string(second);
    const std::array<std::string_view, 2> arguments{one, two};
    ShowTheHelp(frame, help, Ui::PlaceArguments(format.Value(), arguments));
    return {};
}

// ---------------------------------------------------------------------------------------------------------------
// 23. The experience (0x5abcd0).

// 0x5abe3b..0x5abebd: the done part of the level's experience over what it needs, times 10; 0 if the experience does
// not reach the level's base.
float TheExperienceFill(const Kernel::OwnCharacterRecord& record)
{
    // 0x5abe3b..0x5abe74: the level's experience, in 32 bits.
    const std::uint32_t steps = static_cast<std::uint32_t>(record.level) - 1u;
    std::uint32_t base = 0;
    if (static_cast<std::int32_t>(steps) > 0)
    {
        base = (steps + 9u) * steps * steps * 10u;
        if (steps > 0xffu)
        {
            const std::uint32_t more = steps - 0xffu;
            base += (more + 9u) * more * more * 1000u;
        }
    }
    // 0x5abe77..0x5abebd: fild qword of the two unsigned differences.
    const auto needed = static_cast<double>(record.nextExperience - base);
    const double done = record.experience < base ? 0.0 : static_cast<double>(record.experience - base);
    if (done > 0.0)
        return F32(done / needed * 10.0);
    return 0.0f;
}

// What 0x5abcd0 reads: with a level, the fill's phase and the fraction of its bar; and its help.
Core::Expected<void, std::string> FillTheExperience(Frame& frame, BarView& bar)
{
    const auto own = OwnAccess(frame);
    const Kernel::OwnCharacterRecord& record = frame.own;
    bar.experienceShown = record.level != 0;
    if (bar.experienceShown)
    {
        const float fill = TheExperienceFill(record);
        // 0x5abef0..0x5abf1d: subtracts 1 in the x87 while it is above 1. Infinity (no experience for the next level)
        // does not end.
        double fraction = fill;
        if (fill > 1.0f)
        {
            if (std::isinf(fill))
                return Core::Unexpected(std::string(
                    "0x5abf0a: sin experiencia entre el nivel y el que sigue, la barra del original no termina"));
            fraction = static_cast<double>(fill) - std::ceil(static_cast<double>(fill) - 1.0);
        }
        bar.experienceFraction = F32(fraction);
        bar.experiencePhase = Truncate(fill);
    }
    if (InBarZone(frame.states.bar, BarZone::Experience))
        return HelpWithValues(frame, bar.experienceHelp, ExperienceHelpText, record.experience, record.nextExperience,
                              "0x5ac007");
    return {};
}

// ---------------------------------------------------------------------------------------------------------------
// 24. The AG (0x5a8cc0).

// What 0x5a8cc0 reads: the AG clamped to its maximum (1 at 0), the fill's height in 36, and its help.
Core::Expected<void, std::string> FillTheAg(Frame& frame, BarView& bar)
{
    std::uint16_t maximum = 1;
    std::uint16_t current = 0;
    {
        const auto own = OwnAccess(frame);
        if (frame.own.maxBp != 0)
            maximum = frame.own.maxBp;
        current = frame.own.bp < maximum ? frame.own.bp : maximum;
    }
    bar.ag = current;
    bar.agMaximum = maximum;
    bar.agHeight = static_cast<std::int32_t>(current) * 36 / static_cast<std::int32_t>(maximum);
    if (InBarZone(frame.states.bar, BarZone::Ag))
        return HelpWithValues(frame, bar.agHelp, AgHelpText, current, maximum, "0x5a8e7e");
    return {};
}

Core::Expected<void, std::string> FillTheMeters(Frame& frame, BarView& bar)
{
    if (auto experience = FillTheExperience(frame, bar); !experience.HasValue())
        return experience;
    return FillTheAg(frame, bar);
}

// ---------------------------------------------------------------------------------------------------------------
// 27. The UI's 3D (0x5ac120) and 28. the grids (0x5f7840).

// 0x5ac209..0x5ac267: the quick slot's potion at (208 + 31 · slot, 454), 20 × 20. With the bar's documents, it stands 2
// units below the top of the zone `quickSlot` of its index (454 − 452 in season1), where a skin may have moved it.
Items::UiItemBox QuickSlotBox(const BarPorts* ports, int slot)
{
    constexpr int PotionLeft = 208;
    constexpr int PotionStep = 31;
    constexpr int PotionTop = 454;
    constexpr int ZoneDrop = 2;
    constexpr float PotionSide = 20.0f;
    const std::optional<Kernel::LayoutBox> zone = BarZoneBox(ports, BarZone::QuickSlot, slot);
    const int left = zone ? zone->left : PotionLeft + PotionStep * slot;
    const int top = zone ? zone->top + ZoneDrop : PotionTop;
    return Items::UiItemBox{
        .x = static_cast<float>(left), .y = static_cast<float>(top), .width = PotionSide, .height = PotionSide};
}

Core::Expected<void, std::string> DrawTheUi3DItems(Frame& frame)
{
    const Ui::PanelState& state = frame.context.world.Panels();
    // The windows' items, on the right edge as their windows.
    std::optional<Ui::HudCanvasScope> canvas;
    canvas.emplace(frame.context, Canvas::Right);
    // 0x5ac1c7 (CL9 milestone 2): 0x41b9e0, the quest window's requested items.
    if (auto quest = Quests::DrawTheQuestItems(frame.context, frame.states.quest, frame.states.tables);
        !quest.HasValue())
        return quest;
    // 0x5ac1cc..0x5ac1df: with 0x78abb00 other than 0 and 3, 0x5f70a0 and the jump to 0x5ac269, without the grids, the
    // cursor item or the quick slots.
    if (state.field78abb00 != 0 && state.field78abb00 != Events::SerialNumberWindow)
        return Events::DrawTheEventChipItems(frame.context, frame.states.events);
    // 0x5f7610: the open grids' items, in their order, and the trainer's box (0x44ad40(0)).
    if (auto grids = DrawTheGridItems(frame.context, frame.panels); !grids.HasValue())
        return grids;
    // The cursor's item goes with the cursor.
    canvas.reset();
    canvas.emplace(frame.context, Canvas::Projected);
    // 0x5ac1e9..0x5ac204: the cursor item (0x5f7b10), with 0x7879fbc above 0 (DrawTheCursorItem checks it), without a
    // pending notice (0x78abb14 at 0: 0x633110 draws the selling one in its dialog) and without the own shop's price
    // dialog (0x78aba60 other than 2).
    constexpr std::int32_t ShopPriceDialog = 2;
    if (frame.context.world.Trade().warningKind == 0 &&
        frame.context.world.PersonalShop().dialogMode != ShopPriceDialog)
    {
        if (auto cursor = DrawTheCursorItem(frame.context); !cursor.HasValue())
            return cursor;
    }
    // 0x5ac209..0x5ac267: the three quick slots, each with 0x5e1480((float)(208 + 31i), 454, 20, 20, type, +4, 0, 0,
    // 0), on the bar.
    canvas.reset();
    canvas.emplace(frame.context, Canvas::Hud);
    const std::span<const Kernel::ItemState, Kernel::InventoryCellCount> cells(frame.context.world.Inventory().cells);
    for (int slot = 0; slot < 3; ++slot)
    {
        auto found = Items::FindQuickSlotItem(frame.context.hud.quickSlots, cells, slot,
                                              frame.states.movement.gateRequestBlocked != 0);
        if (!found.HasValue())
            return Core::Unexpected(found.Error());
        if (!found.Value())
            continue;
        const Kernel::ItemState& item = cells[*found.Value()];
        const Tables::ItemCode type = Tables::SignedItemCode(item.id);
        const Items::UiItemBox box = QuickSlotBox(frame.states.bar, slot);
        if (auto drawn = Items::DrawUiItem(frame.context, box, type, item.scalar1Low, 0, 0, false); !drawn.HasValue())
            return drawn;
    }
    return {};
}

// 0x5ac120 closes the 2D and sets up its 1° projection of the whole screen, with the camera at the origin and depth
// on: the items' pass (Items/UiItemDrawing.h), which the first one to draw opens. At the end (0x5ac269..0x5ac2bb) it
// puts back the world camera without its turn in 0x7d366f0 and 0x7d36834 (P-C73) and opens the 2D again.
Core::Expected<void, std::string> DrawTheUi3D(Frame& frame)
{
    auto drawn = DrawTheUi3DItems(frame);
    if (frame.context.uiItems != nullptr)
        Items::CloseUiItemPass(*frame.context.uiItems);
    return drawn;
}

// 0x5f7840.
Core::Expected<void, std::string> DrawTheGrids(Frame& frame)
{
    return DrawTheGridNumbers(frame.context, frame.panels, frame.states.inventory, frame.states.gridNumbers);
}

// ---------------------------------------------------------------------------------------------------------------
// The bar's skill (0x5a5860, 0x40ca20 and 0x5531d0).

bool IsRiding(Tables::ModelSlot pet)
{
    return pet == UniriaModel || pet == DinorantModel || pet == FenrirModel;
}

// 0x40ca20(skill, energy, leadership): whether the character falls short of the skill. The energy it asks for is the
// Skill.bmd record's (+0x2c · +0x20 · 4 / 100 + 20), except the table's, and leadership (+0x2e) is only checked when
// the one asked for is above 0.
Core::Expected<bool, std::string> CannotUseTheSkill(Frame& frame, std::uint32_t skill, std::int32_t energy,
                                                    std::int32_t leadership)
{
    auto record = SkillRecordOf(frame, skill, "0x40ca20");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    const auto entry = SkillAccess(frame, skill);
    std::uint32_t required = ByteAt(record.Value(), 0x2c) * ByteAt(record.Value(), 0x20) * 4u / 100u + 0x14u;
    switch (skill)
    {
    case 0x11:
    case 0x3e:
    case 0x4c:
    case 0x78:
    case 0x79:
    case 0x7a:
    case 0x7b:
        required = 0;
        break;
    case 0x1e:
        required = 30;
        break;
    case 0x1f:
        required = 60;
        break;
    case 0x20:
        required = 90;
        break;
    case 0x21:
        required = 130;
        break;
    case 0x22:
        required = 170;
        break;
    case 0x23:
        required = 210;
        break;
    case 0x24:
        required = 300;
        break;
    case 0x3c:
        required = 15;
        break;
    default:
        break;
    }
    const bool withoutEnergy = (skill >= 0x43 && skill <= 0x48) || (skill > 0x11 && skill < 0x17) ||
                               (skill > 0x28 && skill < 0x2c) || (skill > 0x2e && skill < 0x32) || skill == 0x18 ||
                               skill == 0x33 || skill == 0x34 || skill == 0x37 || skill == 0x38 || skill == 0x2c ||
                               skill == 0x2d || skill == 0x2e || skill == 0x39 || skill == 0x49 || skill == 0x4a;
    if (withoutEnergy)
        required = 0;
    const auto leadershipRequired = static_cast<std::int32_t>(LittleEndianAt(record.Value(), 0x2e, 2));
    if (0 < leadership && leadership < leadershipRequired)
        return true;
    return energy < static_cast<std::int32_t>(required);
}

// What 0x5531d0(index, x, y, w, h) reads: the skill's delay (+0x76c of the own record) over its Skill.bmd total, as the
// part of the icon's height it covers from the bottom up; 0 without a delay. Nobody writes it until CL9.2.
Core::Expected<float, std::string> TheSkillDelay(Frame& frame, std::uint32_t index)
{
    const auto own = OwnAccess(frame);
    if (index >= frame.own.skillDelays.size())
        return Core::Unexpected(std::format("0x5531f9: la espera {} pasa del equipo del registro propio", index));
    const std::int32_t delay = frame.own.skillDelays[index];
    if (delay <= 0)
        return 0.0f;
    const std::optional<std::uint8_t> skill = frame.own.SkillAt(index);
    if (!skill)
        return Core::Unexpected(
            std::format("0x5532a3: la skill {} del registro propio (+0x6c + {}) no está en MuRet", index, index));
    auto record = SkillRecordOf(frame, *skill, "0x5531d0");
    if (!record.HasValue())
        return Core::Unexpected(record.Error());
    std::int32_t total = 0;
    {
        const auto entry = SkillAccess(frame, *skill);
        total = static_cast<std::int32_t>(LittleEndianAt(record.Value(), 0x28, 4));
    }
    return F32(static_cast<double>(delay) / static_cast<double>(total) * static_cast<double>(SkillIconHeight));
}

bool TintedByThePetOrTheMap(Frame& frame, std::uint32_t skill, std::uint8_t kind)
{
    const Tables::ModelSlot pet = Tables::SignedModelSlot(frame.hero.pet.model);
    const Maps::MapId map = frame.context.world.CurrentMap();
    bool tinted = false;
    if ((skill == 0x2c || skill == 0x2d || skill == 0x2e || skill == 0x39 || skill == 0x49 || skill == 0x4a) &&
        (map != CastleSiegeMap || !frame.context.world.CastleFlags().siegeActive))
        tinted = true;
    if ((frame.hero.flags78 & 0x200u) != 0x200u && kind == 2)
        tinted = true;
    if (skill == 0x2f)
    {
        if (!IsRiding(pet))
            tinted = true;
    }
    else if (((skill > 0x11 && skill < 0x18) || skill == 0x38) && IsRiding(pet))
        tinted = true;
    return tinted;
}

bool TintedByThePartyOrTheHelper(Frame& frame, std::uint32_t skill)
{
    const Maps::MapId map = frame.context.world.CurrentMap();
    bool tinted = false;
    // 0x5a5c43 and 0x5a5de2: the helper without durability, read with a nested access to the record.
    const auto helperWornOut = [&frame]
    {
        const auto nested = OwnAccess(frame);
        return frame.own.equipment[HelperSlot].durability == 0;
    };
    if (skill == 0x3f)
    {
        if (frame.context.hud.partyCount < 1)
            tinted = true;
    }
    else if (skill == 0x3e && helperWornOut())
        tinted = true;
    if (map < FirstChaosCastleMap || map > LastChaosCastleMap)
    {
        if (skill == 0x3e && helperWornOut())
            tinted = true;
    }
    else if (skill == 0x3e || skill == 0x31 || (skill > 0x77 && skill < 0x7c))
        tinted = true;
    return tinted;
}

// Whether the skill is drawn tinted red: it cannot be used.
Core::Expected<bool, std::string> IsTheSkillTinted(Frame& frame, std::uint32_t skill)
{
    std::uint8_t kind = 0;
    {
        auto record = SkillRecordOf(frame, skill, "0x5a5926");
        if (!record.HasValue())
            return Core::Unexpected(record.Error());
        const auto entry = SkillAccess(frame, skill);
        kind = ByteAt(record.Value(), 0x31);
    }
    bool tinted = TintedByThePetOrTheMap(frame, skill, kind);
    const std::int32_t energy = frame.own.word30 + frame.own.energy;
    auto cannot = CannotUseTheSkill(frame, skill, energy, 0);
    if (!cannot.HasValue())
        return Core::Unexpected(cannot.Error());
    if (cannot.Value())
        tinted = true;
    if (TintedByThePartyOrTheHelper(frame, skill))
        tinted = true;
    cannot = CannotUseTheSkill(frame, skill, energy, frame.own.word36 + frame.own.leadership);
    if (!cannot.HasValue())
        return Core::Unexpected(cannot.Error());
    if (cannot.Value())
        tinted = true;
    return tinted;
}

// The skill's icon in the view: its atlas and its cell (0x5a6140..0x5a61b4, and 0x4c's at 0x5a6178); true for the
// command skills, which carry their number instead of a key (0x5a61e7).
bool PutTheIcon(std::uint32_t skill, BarSkill& icon)
{
    if (skill >= 0x78 && skill <= 0x7c)
    {
        icon.art = CommandArt;
        icon.cell = static_cast<int>(skill) - 0x78;
        return true;
    }
    if (skill == 0x4c)
    {
        icon.art = CommandArt;
        icon.cell = 4;
        return false;
    }
    const bool first = skill < 0x39;
    icon.art = first ? SkillArt : Skill2Art;
    icon.cell = static_cast<int>(skill) - (first ? 1 : 0x39);
    return skill > 0x71;
}

// What 0x5a5860(index, x, y, w, h) reads: skill `index` of the own record (+0x6c + index; from 0x78 on, the index is
// the skill), whether it can be used, its delay and its number. Skill 0 leaves the icon without art.
Core::Expected<void, std::string> FillTheSkillIcon(Frame& frame, std::uint32_t index, BarSkill& icon)
{
    icon.slot = static_cast<int>(index);
    std::uint8_t key = 0xff;
    {
        const auto own = OwnAccess(frame);
        std::uint32_t skill = index;
        if (index <= 0x77)
        {
            const std::optional<std::uint8_t> fromRecord = frame.own.SkillAt(index);
            if (!fromRecord)
                return Core::Unexpected(std::format(
                    "0x5a58c4: la skill {} del registro propio (+0x6c + {}) no está en MuRet", index, index));
            skill = *fromRecord;
        }
        if (skill == 0)
            return {};
        auto tinted = IsTheSkillTinted(frame, skill);
        if (!tinted.HasValue())
            return Core::Unexpected(std::move(tinted).Error());
        icon.unusable = tinted.Value();
        if (PutTheIcon(skill, icon))
        {
            // 0x5a61e7: the command skill's number, from 1.
            icon.number = static_cast<int>(skill) - 0x77;
            icon.numbered = true;
            return {};
        }
        auto delay = TheSkillDelay(frame, index);
        if (!delay.HasValue())
            return Core::Unexpected(std::move(delay).Error());
        icon.delay = delay.Value();
        // 0x5a630b..0x5a6325: read the key before the own close; the number goes after (0x5a6374..0x5a63b6).
        const std::size_t place = frame.context.chosenSlot.value_or(0);
        if (place < frame.own.skillKeys.size() && index < Kernel::OwnSkillKeyBytes)
            key = frame.own.skillKeys[place][index];
    }
    if (key != 0xff)
    {
        icon.number = key;
        icon.numbered = true;
    }
    return {};
}

// 0x421b90: the four orders only with the raven, with no other class gate.
Core::Expected<void, std::string> FillTheRavenOrders(Frame& frame, BarView& bar)
{
    if (!frame.hero.darkSpirit)
        return {};
    for (std::uint32_t order = 0; order < 4; ++order)
    {
        const std::uint32_t slot = 0x78 + order;
        BarSkill icon;
        icon.chosen = slot == frame.hero.skillIndex;
        icon.column = static_cast<int>(order);
        if (auto filled = FillTheSkillIcon(frame, slot, icon); !filled.HasValue())
            return filled;
        bar.ravenOrders.push_back(std::move(icon));
    }
    return {};
}

// 0x5a9f9a..0x5aa356: the 64 slots with the outer own access open. The drawing goes down 46 only once; the native
// hitboxes go down 52 (0x5a083c), so they are kept independent. There is no third row or paging.
Core::Expected<void, std::string> FillTheSkillList(Frame& frame, BarView& bar)
{
    constexpr int RowSize = 20;
    bar.skillListWidth = std::min(static_cast<int>(frame.own.byte6a) - static_cast<int>(frame.own.byte6b), RowSize);
    int shown = 0;
    int column = 0;
    int row = 0;
    for (std::uint32_t slot = 0; slot < 64; ++slot)
    {
        const std::uint8_t skill = frame.own.SkillAt(slot).value_or(0);
        if (skill == 0 || (skill >= 0x43 && skill <= 0x48))
            continue;
        auto record = SkillRecordOf(frame, skill, "0x5aa181");
        if (!record.HasValue())
            return Core::Unexpected(record.Error());
        std::uint8_t hidden = 0;
        {
            const auto entry = SkillAccess(frame, skill);
            hidden = ByteAt(record.Value(), 0x31);
        }
        if (hidden == 1)
            continue;
        if (shown == RowSize)
        {
            ++row;
            column = 0;
        }
        BarSkill icon;
        icon.chosen = slot == frame.hero.skillIndex;
        icon.column = column;
        icon.row = row;
        ++shown;
        ++column;
        if (auto filled = FillTheSkillIcon(frame, slot, icon); !filled.HasValue())
            return filled;
        bar.skillList.push_back(std::move(icon));
    }
    return FillTheRavenOrders(frame, bar);
}

// ---------------------------------------------------------------------------------------------------------------
// 29. The main bar (0x5a9630).

// What the orbs read (0x5a9796..0x5a9934): life and mana clamped to their maximums, the missing part over the maximum
// (fidiv: with a maximum of 0, NaN), the poison, the low life's sound and their helps.
Core::Expected<void, std::string> FillTheOrbs(Frame& frame, BarView& bar)
{
    std::uint16_t maxLife = 0;
    std::uint16_t life = 0;
    std::uint16_t maxMana = 0;
    std::uint16_t mana = 0;
    {
        const auto own = OwnAccess(frame);
        maxLife = frame.own.maxLife;
        life = frame.own.life < maxLife ? frame.own.life : maxLife;
        maxMana = frame.own.maxMana;
        mana = frame.own.mana < maxMana ? frame.own.mana : maxMana;
    }
    bar.life.value = life;
    bar.life.maximum = maxLife;
    bar.life.missing = F32(static_cast<double>(maxLife - life) / static_cast<double>(maxLife));
    bar.mana.value = mana;
    bar.mana.maximum = maxMana;
    bar.mana.missing = F32(static_cast<double>(maxMana - mana) / static_cast<double>(maxMana));
    if (life != 0 && static_cast<double>(life) / static_cast<double>(maxLife) < static_cast<double>(0.2f))
        frame.context.RequestSound(Audio::SoundId{0x22});
    // 0x5a97fb: the green orb with poison (+0x78 & 1).
    bar.poisoned = (frame.hero.flags78 & 1u) == 1u;
    if (InBarZone(frame.states.bar, BarZone::Life))
    {
        if (auto help = HelpWithValues(frame, bar.life.help, LifeHelpText, life, maxLife, "0x5a9881"); !help.HasValue())
            return help;
    }
    if (InBarZone(frame.states.bar, BarZone::Mana))
        return HelpWithValues(frame, bar.mana.help, ManaHelpText, mana, maxMana, "0x5a9934");
    return {};
}

// The party, character and inventory buttons: their help and whether they are open, pressed.
Core::Expected<void, std::string> FillTheBarButtons(Frame& frame, BarView& bar)
{
    struct Button
    {
        std::string_view zone;
        std::size_t help = 0;
        Ui::PanelId panel = 0;
        BarHelp& shownHelp;
        bool& open;
    };
    const std::array<Button, 3> buttons{
        {{BarZone::Party, PartyHelpText, Ui::PartyPanel, bar.partyHelp, bar.partyOpen},
         {BarZone::Character, CharacterHelpText, Ui::CharacterPanel, bar.characterHelp, bar.characterOpen},
         {BarZone::Inventory, InventoryHelpText, Ui::InventoryPanel, bar.inventoryHelp, bar.inventoryOpen}}};
    for (const Button& button : buttons)
    {
        if (InBarZone(frame.states.bar, button.zone))
        {
            if (auto help = HelpWithText(frame, button.shownHelp, button.help, "0x5a99a0"); !help.HasValue())
                return help;
        }
        button.open = frame.panels.IsOpen(button.panel);
    }
    return {};
}

Core::Expected<void, std::string> FillTheBarUnderTheIcons(Frame& frame, BarView& bar)
{
    if (auto orbs = FillTheOrbs(frame, bar); !orbs.HasValue())
        return orbs;
    return FillTheBarButtons(frame, bar);
}

// 0x5a9de6: 0x40a5b0, the commands button; and the guild's.
Core::Expected<void, std::string> FillTheCommandsAndGuildButtons(Frame& frame, BarView& bar)
{
    if (InBarZone(frame.states.bar, BarZone::CommandsHelp))
    {
        if (auto help = HelpWithText(frame, bar.commandsHelp, CommandsHelpText, "0x40a5f6"); !help.HasValue())
            return help;
    }
    bar.commandsOpen = frame.context.world.Panels().delegated.commands != 0;
    if (InBarZone(frame.states.bar, BarZone::Guild))
    {
        if (auto help = HelpWithText(frame, bar.guildHelp, GuildHelpText, "0x5a9cb2"); !help.HasValue())
            return help;
    }
    bar.guildOpen = frame.panels.IsOpen(Ui::GuildPanel);
    return {};
}

// With skills (+0x6a), the hero's one and, open, the list, with the own record open around them.
Core::Expected<void, std::string> FillTheSkills(Frame& frame, BarView& bar)
{
    const auto own = OwnAccess(frame);
    bar.skillShown = frame.own.byte6a != 0;
    if (!bar.skillShown)
        return {};
    bar.skill.chosen = true;
    if (auto icon = FillTheSkillIcon(frame, frame.hero.skillIndex, bar.skill); !icon.HasValue())
        return icon;
    bar.skillListOpen = frame.context.world.GameUi().skillListOpen != 0;
    if (!bar.skillListOpen)
        return {};
    return FillTheSkillList(frame, bar);
}

// The hero's cell, the life and the mana, and the quick slots' counts.
Core::Expected<void, std::string> FillTheBarNumbers(Frame& frame, BarView& bar)
{
    {
        const Models::LogicalAccess access(frame.context.cellXDepth, frame.context.random,
                                           Models::SmallLogicalCloseRandoms);
        bar.cellX = frame.hero.cellX;
    }
    {
        const Models::LogicalAccess access(frame.context.cellYDepth, frame.context.random,
                                           Models::SmallLogicalCloseRandoms);
        bar.cellY = frame.hero.cellY;
    }
    {
        const auto own = OwnAccess(frame);
        bar.lifeNumber = frame.own.life;
        bar.manaNumber = frame.own.mana;
    }
    const std::span<const Kernel::ItemState, Kernel::InventoryCellCount> cells(frame.context.world.Inventory().cells);
    for (int slot = 0; slot < 3; ++slot)
    {
        auto count = Items::CountQuickSlotItems(frame.context.hud.quickSlots, cells, slot);
        if (!count.HasValue())
            return Core::Unexpected(count.Error());
        bar.quickSlotCounts[static_cast<std::size_t>(slot)] = count.Value();
    }
    return {};
}

Core::Expected<void, std::string> FillTheBarOverTheIcons(Frame& frame, BarView& bar)
{
    if (auto buttons = FillTheCommandsAndGuildButtons(frame, bar); !buttons.HasValue())
        return buttons;
    if (auto skills = FillTheSkills(frame, bar); !skills.HasValue())
        return skills;
    return FillTheBarNumbers(frame, bar);
}

// The batch as the layer's ported drawing left it (bar Task 4's BarDrawing, which bar Task 7 deleted), for the next
// ported piece: the back with the opaque blend; the meters with the normal one and the AG number's color, or white
// after the AG's help (0x554340 leaves white); the bar under the icons white and the bar over them the numbers' color,
// both with the normal blend. SetBlend turns the texture on, and the alpha test only with the normal blend.
void LeaveTheBatchAsTheBarLeftIt(BarLayer layer, const BarView& bar, Render::SpriteBatch& sprites)
{
    constexpr Color NumberColor{1.0f, 0.95f, 0.75f, 1.0f};
    switch (layer)
    {
    case BarLayer::Fondo:
        sprites.SetBlend(BlendMode::Opaque);
        return;
    case BarLayer::Medidores:
        sprites.SetBlend(BlendMode::Alpha);
        sprites.SetColor(bar.agHelp.shown ? White : NumberColor);
        return;
    case BarLayer::Barra:
        sprites.SetBlend(BlendMode::Alpha);
        sprites.SetColor(White);
        return;
    case BarLayer::Frente:
        sprites.SetBlend(BlendMode::Alpha);
        sprites.SetColor(NumberColor);
        return;
    }
}

// The layer at its point of the frame: the batch as its ported drawing left it, and the layer to the bar's documents
// if the scene has them, which draw it there.
void ShowTheLayer(const Frame& frame, BarLayer layer, const BarView& bar)
{
    LeaveTheBatchAsTheBarLeftIt(layer, bar, frame.context.sprites);
    const BarPorts* ports = frame.states.bar;
    if (ports != nullptr && ports->show)
        ports->show(layer, bar);
}

// 0x5a9630: what the bar draws under the friends' and letters' icons, the icons, and what it draws over them.
Core::Expected<void, std::string> DrawTheMainBar(Frame& frame, BarView& bar)
{
    Ui::GameHudContext& context = frame.context;
    if (auto under = FillTheBarUnderTheIcons(frame, bar); !under.HasValue())
        return under;
    ShowTheLayer(frame, BarLayer::Barra, bar);
    // 0x5a9c98..0x5a9dd3: with the mouse over the friends button, the three-line help (texts 1043 to 1045) that
    // 0x78793c8 builds and 0x5af090 draws, the tooltip one of milestone 4; it only draws, but the icons that follow
    // come out with the blend and color it leaves (P-C63), which ShowTheLayer left. 0x5a9ddb: 0x4a5120, the friends and
    // letters icons of the old UI (CL9 milestone 10), with the world's window list.
    const Ui::FriendIconsView icons = Ui::FillTheFriendIcons(context.world.OldWindows());
    const FriendIconsPorts* iconsPorts = frame.states.friendIcons;
    if (iconsPorts != nullptr && iconsPorts->show)
        iconsPorts->show(icons);
    if (auto over = FillTheBarOverTheIcons(frame, bar); !over.HasValue())
        return over;
    ShowTheLayer(frame, BarLayer::Frente, bar);
    // 0x5aa980: 0x621a90, the pops of the 2D matrices, which MuRet sets up per pass.
    return {};
}

// ---------------------------------------------------------------------------------------------------------------
// 4. Who holds the castle switches (0x5a6fc0), with the object at 0x5767924 that the B2 20 builds.

// 0x5a71af..0x5a71d9: the hero's zone, X in 150..200 and Y in 180..230 (JL and JG, edges inside).
constexpr std::uint8_t SwitchZoneLeft = 0x96;
constexpr std::uint8_t SwitchZoneRight = 0xc8;
constexpr std::uint8_t SwitchZoneTop = 0xb4;
constexpr std::uint8_t SwitchZoneBottom = 0xe6;
// 0x5a71eb and 0x5a72f3: the first line at y 150 and the next one 15 lower, at x 0.
constexpr int SwitchLinesTop = 0x96;
constexpr int SwitchLineStep = 0xf;
constexpr std::size_t SwitchHolderText = 1981; // 0x774e358
// 0x5a7207..0x5a7295: each half's side (+7) against the bits of the hero's +0x78.
constexpr std::array<std::pair<std::uint32_t, std::uint8_t>, 3> SwitchSides{
    {{std::uint32_t{0x80000}, std::uint8_t{2}},
     {std::uint32_t{0x400000}, std::uint8_t{3}},
     {std::uint32_t{0x800000}, std::uint8_t{4}}}};

// A sprintf %s on the object from `at`: up to the first 0. With none before the end of the 0x36 bytes, the original
// keeps reading the heap that follows (Q-C1403): std::nullopt.
std::optional<std::string> HolderText(const std::array<std::uint8_t, CastleSiege::SwitchHoldersSize>& holders,
                                      std::size_t at)
{
    std::string text;
    for (std::size_t i = at; i < holders.size(); ++i)
    {
        if (holders[i] == 0)
            return text;
        text.push_back(static_cast<char>(holders[i]));
    }
    return std::nullopt;
}

Core::Expected<void, std::string> DrawTheSwitchHolders(Frame& frame)
{
    auto& storage = frame.states.castle.castleSiegeInfo;
    if (!storage)
        return {};
    // 0x5a6fdb..0x5a71aa: the hero's X (+0x41c) and Y (+0x420), each with its access to the protection table.
    std::uint8_t x = 0;
    std::uint8_t y = 0;
    {
        const Models::LogicalAccess access(frame.context.cellXDepth, frame.context.random,
                                           Models::SmallLogicalCloseRandoms);
        x = frame.hero.cellX;
    }
    {
        const Models::LogicalAccess access(frame.context.cellYDepth, frame.context.random,
                                           Models::SmallLogicalCloseRandoms);
        y = frame.hero.cellY;
    }
    if (x < SwitchZoneLeft || x > SwitchZoneRight || y < SwitchZoneTop || y > SwitchZoneBottom)
    {
        // 0x5a730d: 0x4e05f0 frees the object.
        storage.reset();
        return {};
    }
    const auto& holders = *storage;
    for (std::size_t half = 0; half < 2; ++half)
    {
        const std::size_t base = half * CastleSiege::SwitchHolderHalf;
        // 0x5a71f0: JBE, the unsigned byte at 0.
        if (holders[base + CastleSiege::HolderShownAt] == 0)
            continue;
        const std::uint8_t side = holders[base + CastleSiege::HolderSideAt];
        bool withName = false;
        for (const auto& [flag, sideOfFlag] : SwitchSides)
            withName = withName || ((frame.hero.flags78 & flag) == flag && side == sideOfFlag);
        auto title = TextOf(frame, SwitchHolderText, "0x5a7227");
        if (!title.HasValue())
            return Core::Unexpected(title.Error());
        const auto guild = HolderText(holders, base + CastleSiege::HolderGuildAt);
        const auto name =
            withName ? HolderText(holders, base + CastleSiege::HolderNameAt) : std::optional<std::string>{};
        if (!guild || (withName && !name))
            return Core::Unexpected(std::format("0x5a6fc0: el %s de la mitad {} del objeto de 0x5767924 no tiene un 0 "
                                                "antes del final de sus 0x36 bytes y sigue leyendo el heap (Q-C1403)",
                                                half));
        const auto number = static_cast<std::int32_t>(half + 1);
        // 0x6c9288, 0x6c9298 and 0x6c92a8 are the same text; 0x6c92b8, without the name.
        const std::string line = withName ? Crt::Sprintf("%s%d / %s / %s", title.Value(), number,
                                                         std::string_view(*guild), std::string_view(*name))
                                          : Crt::Sprintf("%s%d / %s", title.Value(), number, std::string_view(*guild));
        DrawHelp(frame, 0, SwitchLinesTop + (static_cast<int>(half) * SwitchLineStep), line);
    }
    return {};
}

// ---------------------------------------------------------------------------------------------------------------
// 31. The siege panel (0x4125b0).

// 0x5ac421..0x5ac4ea: the chosen object's, by the map (0x6c9dd0) and its type (+2): CursorLeanAgainst (8) for
// Lorencia's 0x85, the Dungeon's 0x3c, Devias' 0x5b and Noria's 0x26, on which the hero sits (Q-C1833); CursorSitDown
// (9) for any other.
std::uint16_t ObjectCursorOf(Maps::MapId map, std::int16_t type)
{
    constexpr std::uint16_t LeanCursor = 8;
    constexpr std::uint16_t SitCursor = 9;
    const bool leans = (map == Maps::LorenciaMap && type == 0x85) || (map == Maps::DungeonMap && type == 0x3c) ||
                       (map == Maps::DeviasMap && type == 0x5b) || (map == Maps::NoriaMap && type == 0x26);
    return leans ? LeanCursor : SitCursor;
}

Core::Expected<void, std::string> DrawTheStatusIndicators(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    const ModuleStates& states = frame.states;
    Kernel::WorldState& world = context.world;
    // 1. 0x5a7520, over the whole screen.
    {
        const Ui::HudCanvasScope stretch(context, Canvas::Stretch);
        DrawTheSands(frame);
    }
    // 2. 0x5a7640..0x5a7cbd: the war and Battle Soccer scoreboards, centered on the world.
    if (auto war = Guild::DrawTheWarScore(context, frame.panels, states.guild, states.events.battleScores);
        !war.HasValue())
        return war;
    // 3. 0x5a89b0: the party's bars, on the world's right edge.
    {
        const Ui::HudCanvasScope right(context, Canvas::Right);
        if (auto life = Party::DrawThePartyLife(context, &states.partyWindow.ports); !life.HasValue())
            return life;
    }
    // 4. 0x5a6fc0: who holds the switches, from the left edge.
    {
        const Ui::HudCanvasScope left(context, Canvas::Left);
        if (auto holders = DrawTheSwitchHolders(frame); !holders.HasValue())
            return holders;
    }
    // 5. 0x42a4d0: the health bars of the 0x7239a8 queue (Hud/HealthBars).
    {
        const Ui::HudCanvasScope projected(context, Canvas::Projected);
        if (auto bars = DrawTheHealthBars(world.HealthBars(), context.projection, context.sprites); !bars.HasValue())
            return bars;
    }
    // 6. 0x42a660, from the left edge, on the screen's top edge (ADR 0031 decision 10).
    const Ui::HudCanvasScope left(context, Canvas::LeftTop);
    return DrawTheStatusIcons(frame);
}

// 7..9. 0x5ab810, 0x5ab210 and 0x5aac20: the warnings' view, in their order.
Core::Expected<void, std::string> FillTheWarnings(Frame& frame)
{
    frame.notices.colours = ColoursSoFar(frame);
    auto arrows = FillTheArrows(frame);
    if (!arrows.HasValue())
        return Core::Unexpected(arrows.Error());
    auto top = FillTheHelper(frame, arrows.Value());
    if (!top.HasValue())
        return Core::Unexpected(top.Error());
    return FillTheDurability(frame, top.Value());
}

Core::Expected<void, std::string> DrawTheHeroWarnings(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    // 7..9, on the world's right edge and the screen's top edge (ADR 0031 decision 10).
    {
        const Ui::HudCanvasScope right(context, Canvas::RightTop);
        if (auto warnings = FillTheWarnings(frame); !warnings.HasValue())
            return warnings;
        ShowTheNotices(frame, HeroNoticeLayer::Warnings);
    }
    // 10. The macro, centered on the world.
    FillTheMacroTime(frame);
    ShowTheNotices(frame, HeroNoticeLayer::Macro);
    // 11.
    context.sprites.SetColor(White);
    return DrawTheEventObject(frame);
}

// 12. 0x5a9050: the bubbles and the names over the heads (0x77e1be0, Chat/ChatBubbleDraw). It draws no rand() and
// writes in each entry where it ended up (+0x278..+0x284), which the right click of 0x557650 reads. The view and then
// its document, if the scene has one; nothing is drawn otherwise.
Core::Expected<void, std::string> DrawTheBubbles(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    Kernel::HudState& hud = context.hud;
    Chat::ChatBubbleDrawContext bubbles{.world = context.world,
                                        .chat = frame.states.chat,
                                        .projection = context.projection,
                                        .sprites = context.sprites,
                                        .text = context.text,
                                        .dcFont = hud.dcFont,
                                        .textColors = hud.textColors,
                                        .clampBoxes = hud.durabilityWarning,
                                        .boxWidth = hud.arrowsTextWidth,
                                        .boxHeight = hud.arrowsTextHeight,
                                        .mouse = context.mouse,
                                        .blink = hud.messageFrame.areaBlink,
                                        .texts = context.texts};
    Chat::BubblesView view;
    auto filled = Chat::FillTheChatBubbles(bubbles, view);
    const Chat::BubblePorts& ports = frame.states.chat.bubblePorts;
    // On an error nothing is shown: the frame fails.
    if (filled.HasValue() && ports.show)
        ports.show(view);
    Chat::LeaveTheBubblesBatch(view, context.sprites);
    return filled;
}

// 13. 0x451d10 and 0x451c20: the signs of the singleton at 0x7245c8 (PersonalShop/ShopSigns). With none (+0xc at 0),
// nothing; with some, 0x5bb8d0 with its rand(), their place (0x451d60), the spread so they do not overlap (0x451e40),
// the count of +0x10 and each sign (0x452a10).
Core::Expected<void, std::string> DrawTheSigns(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    PersonalShop::ShopSignDrawContext signs{.world = context.world,
                                            .panels = frame.panels,
                                            .projection = context.projection,
                                            .sprites = context.sprites,
                                            .text = context.text,
                                            .dcFont = context.hud.dcFont,
                                            .texts = context.texts};
    PersonalShop::ShopSignsView view;
    auto filled = PersonalShop::FillTheShopSigns(signs, view);
    const PersonalShop::ShopSignsPorts* ports = frame.states.shopSigns;
    if (filled.HasValue() && ports != nullptr && ports->show)
        ports->show(view);
    return filled;
}

Core::Expected<void, std::string> DrawTheBubblesAndSigns(Frame& frame)
{
    const Ui::HudCanvasScope projected(frame.context, Canvas::Projected);
    if (auto bubbles = DrawTheBubbles(frame); !bubbles.HasValue())
        return bubbles;
    return DrawTheSigns(frame);
}

// The log at its point of the frame: its boxes where its document put them (the original's without one), written for
// the step of the next frame, and then the document draws it.
void ShowTheChatLog(Frame& frame, const Chat::ChatViews& views)
{
    Ui::GameHudContext& context = frame.context;
    const Chat::ChatPorts& ports = frame.states.chat.ports;
    std::optional<Chat::ChatPlace> place;
    if (ports.place)
        place = ports.place(views, Chat::ChatLayer::Log);
    context.hud.chatLogLayout = place ? place->log : Kernel::ChatLogLayout{};
    Chat::LeaveTheLogBatch(views.log, context.sprites);
    if (ports.show)
        ports.show(Chat::ChatLayer::Log, views);
}

// The banner's view and then its document, if the scene has one, and the batch as the original left it.
Core::Expected<void, std::string> DrawTheSlideBanner(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    Kernel::WorldState& world = context.world;
    Kernel::HudState& hud = context.hud;
    Ui::SlidesView view;
    auto filled = Ui::FillTheSlides(hud.slides,
                                    Ui::SlideDrawContext{.sprites = context.sprites,
                                                         .text = context.text,
                                                         .dcFont = hud.dcFont,
                                                         .textColors = hud.textColors,
                                                         .mouseX = context.mouse.x,
                                                         .mouseY = context.mouse.y,
                                                         .slidesOn = frame.states.chat.slidesOn,
                                                         .time = &world.Time()},
                                    view);
    const Ui::SlidesPorts* ports = frame.states.slides;
    // On the Q-C518 error nothing is shown: the frame fails.
    if (filled.HasValue() && ports != nullptr && ports->show)
        ports->show(view);
    Ui::LeaveTheSlidesBatch(view, context.sprites);
    return filled;
}

Core::Expected<void, std::string> DrawTheDuelSlidesClockAndLog(Frame& frame)
{
    Ui::GameHudContext& context = frame.context;
    const ModuleStates& states = frame.states;
    Kernel::WorldState& world = context.world;
    Kernel::HudState& hud = context.hud;
    // 14. 0x5a6cc0: the duel score, with 0x78abad8, which the AA turns on (CL9 milestone 7).
    Social::DrawTheDuelScore(context, frame.panels, &states.social.duelPorts);
    // 15. 0x46b090: the Slide.bmd banner ([0x5763528]), over the bar, as wide as it.
    std::optional<Ui::HudCanvasScope> canvas;
    canvas.emplace(context, Canvas::Hud);
    if (auto slides = DrawTheSlideBanner(frame); !slides.HasValue())
        return slides;
    // 16. 0x413ca0.
    canvas.reset();
    CastleSiege::DrawTheBattleClock(context, states.castle);
    // 17. [[0x576350c]] + 0x14: the chat log (0x479080), on the left edge: above the bar in its window, on the
    // screen's top edge outside it (ADR 0031 decision 10).
    canvas.emplace(context, world.GameUi().chatModes.placement == 1 ? Canvas::Left : Canvas::LeftTop);
    Chat::ChatViews chatViews;
    chatViews.log = Chat::FillTheChatLog(states.chat.log, hud.chatFrame, world.GameUi().chatModes,
                                         Chat::ChatLogDrawContext{.sprites = context.sprites,
                                                                  .text = context.text,
                                                                  .dcFont = hud.dcFont,
                                                                  .textColors = hud.textColors,
                                                                  .time = &world.Time()},
                                         Chat::ChatLogDrawView{.mouseX = context.mouse.x,
                                                               .mouseY = context.mouse.y,
                                                               .leftDown = context.leftDown,
                                                               .chatOpen = world.GameUi().chatOpen,
                                                               .crywolfStage = world.Crywolf().stage,
                                                               .texts = context.texts,
                                                               .layout = hud.chatLogLayout});
    ShowTheChatLog(frame, chatViews);
    return {};
}

// 19. to 24.: the map's banner, the bar's back, the Crywolf interface, the chat input and the meters.
Core::Expected<void, std::string> DrawUpToTheMeters(Frame& frame, BarView& bar)
{
    Ui::GameHudContext& context = frame.context;
    // 19. 0x65dd70: the banner with the map's name ([0x5763534]).
    DrawTheMapBanner(frame);
    // 20. 0x5a9290.
    FillTheBottomBar(frame, bar);
    ShowTheLayer(frame, BarLayer::Fondo, bar);
    // 21. 0x4365c0: the Crywolf interface (Events/Crywolf/CrywolfInterfaceDrawing), which always starts with
    // 0x620a00(1); the trace shows it before the experience.
    if (auto crywolf = Events::Crywolf::DrawTheCrywolfInterface(context); !crywolf.HasValue())
        return crywolf;
    // 22. 0x5aa9a0.
    DrawTheChatInput(frame);
    // 23. and 24. 0x5abcd0 and 0x5a8cc0.
    if (auto meters = FillTheMeters(frame, bar); !meters.HasValue())
        return meters;
    ShowTheLayer(frame, BarLayer::Medidores, bar);
    return {};
}

// 25. to 29.: the siege's battle skill, the Crywolf contract, the UI's 3D, the grids and the main bar.
Core::Expected<void, std::string> DrawUpToTheMainBar(Frame& frame, BarView& bar)
{
    Ui::GameHudContext& context = frame.context;
    // 25. 0x652c90.
    if (auto siege = CastleSiege::DrawTheBattleSkill(context, frame.states.castle, Tooltips::DrawTheSkillTooltip);
        !siege.HasValue())
        return siege;
    // 26. 0x436240: the text color and the window of the Crywolf contract (Events/Crywolf/CrywolfInterfaceDrawing).
    if (auto contract = Events::Crywolf::DrawTheCrywolfContract(context); !contract.HasValue())
        return contract;
    // 27. and 28. 0x5ac120 and 0x5f7840.
    if (auto ui3D = DrawTheUi3D(frame); !ui3D.HasValue())
        return ui3D;
    {
        const Ui::HudCanvasScope right(context, Canvas::Right);
        if (auto grids = DrawTheGrids(frame); !grids.HasValue())
            return grids;
    }
    // 29. 0x5a9630.
    return DrawTheMainBar(frame, bar);
}

// 0x4125b0: the siege's battle panel, at x 489 against the right edge.
Core::Expected<void, std::string> DrawTheSiegePanel(Frame& frame)
{
    const Ui::HudCanvasScope right(frame.context, Canvas::Right);
    return CastleSiege::DrawTheBattlePanel(frame.context, frame.states.castle);
}
} // namespace

Core::Expected<void, std::string> DrawTheHud(Ui::GameHudContext& context, const ModuleStates& states)
{
    Kernel::WorldState& world = context.world;
    Ui::PanelRegistry panels(world, context.random);
    Frame frame{
        .context = context, .states = states, .own = world.OwnCharacter(), .hero = world.Hero(), .panels = panels};
    context.hud.textColors.text = Render::PackedColor{0xffffffffu};
    if (auto scores = DrawTheStatusIndicators(frame); !scores.HasValue())
        return scores;
    if (auto warnings = DrawTheHeroWarnings(frame); !warnings.HasValue())
        return warnings;
    if (auto texts = DrawTheBubblesAndSigns(frame); !texts.HasValue())
        return texts;
    if (auto banners = DrawTheDuelSlidesClockAndLog(frame); !banners.HasValue())
        return banners;
    // 18. 0x5f7440, on the right edge.
    {
        const Ui::HudCanvasScope right(context, Canvas::Right);
        if (auto windows = DrawTheWindows(frame); !windows.HasValue())
            return windows;
    }
    // 19. to 29., with the bar's view that its four points fill in turn.
    BarView bar;
    if (auto meters = DrawUpToTheMeters(frame, bar); !meters.HasValue())
        return meters;
    if (auto mainBar = DrawUpToTheMainBar(frame, bar); !mainBar.HasValue())
        return mainBar;
    // 30. 0x5e9b10, which starts with the keypad's mode (0x78abb20).
    if (auto keypad = Warehouse::DrawTheKeypad(frame.context, states.npcWindows); !keypad.HasValue())
        return keypad;
    // 31. With no window, 0x4125b0.
    return DrawTheSiegePanel(frame);
}

Core::Expected<void, std::string> DrawTheOverlays(Ui::GameHudContext& context, const ModuleStates& states)
{
    Kernel::WorldState& world = context.world;
    const std::int32_t& mode = world.Panels().overlayMode;
    // 0x5b0559..0x5b06ac: the first F1 help, and the mode again.
    if (mode == Ui::FirstHelpMode)
    {
        if (auto drawn = Tooltips::DrawTheFunctionHelp(context, Ui::FirstHelpMode); !drawn.HasValue())
            return drawn;
    }
    if (mode == Ui::SecondHelpMode)
        return Tooltips::DrawTheFunctionHelp(context, Ui::SecondHelpMode);
    if (mode == Ui::ItemHelpMode)
        return Tooltips::DrawTheItemHelp(context);
    // 0x5b10cf..0x5b10e0: IsOpen(2), the /move window, at the left edge as in the original.
    Ui::PanelRegistry panels(world, context.random);
    if (panels.IsOpen(Ui::MovePanel))
    {
        const Ui::HudCanvasScope left(context, Canvas::Left);
        return ShowTheMoveWindow(context, states.tables, states.move);
    }
    return {};
}

namespace
{
// MuRet: the width and the x around the mouse times Ui::CursorWidthScale, so the cursors stay square on a wide screen.
double CursorWidth(const Ui::GameHudContext& context)
{
    return static_cast<double>(Ui::CursorWidthScale(context.sprites.Screen()));
}

void DrawTheCursor(Ui::GameHudContext& context, std::uint16_t slot)
{
    const double wide = CursorWidth(context);
    Quad(context.sprites, slot, F32(static_cast<double>(context.mouse.x) - 2.0 * wide),
         F32(static_cast<double>(context.mouse.y) - 2.0), F32(24.0 * wide), 24.0f, 0.0f, 0.0f, 1.0f, 1.0f);
}

Core::Expected<std::uint16_t, std::string> TheObjectCursor(Kernel::WorldState& world, std::int32_t target)
{
    Kernel::WorldMap& map = world.Map();
    const Kernel::WorldObject* object = Kernel::RegisteredObject(map.objects, map.registrations, target);
    if (object == nullptr)
        return Core::Unexpected(std::format("0x5ac42d: la entrada {} del registro (0x7d34820) no tiene un objeto "
                                            "del mapa",
                                            target));
    return ObjectCursorOf(world.CurrentMap(), object->type);
}

// 0x5ac53c..0x5ac60b (CL9 milestone 3): attackable (0x558bb0) and the mouse outside the UI (0x775857c), the attack one
// (4, or 0x68d in 30); otherwise, the commands one with IsOpen(0x200) or the normal one (0x5ac818).
Core::Expected<std::uint16_t, std::string> TheChosenCursor(Ui::GameHudContext& context, const ModuleStates& states,
                                                           Ui::PanelRegistry& panels)
{
    Kernel::WorldState& world = context.world;
    const auto attackable = Combat::IsAttackable(world, states.guild, context.controlDown);
    if (!attackable.HasValue())
        return Core::Unexpected(attackable.Error());
    if (attackable.Value() && world.GameUi().mouseOnUi == 0)
        return static_cast<std::uint16_t>(world.CurrentMap() == CastleSiegeMap ? 0x68d : 4);
    return static_cast<std::uint16_t>(panels.IsOpen(Ui::CommandsPanel) ? 0x65a : 2);
}

// 0x5ac6d4: fsin(T · 0.02) against 0; the sign is the same on any CPU.
void DrawTheTurningRepairCursor(Ui::GameHudContext& context)
{
    const double turn = Math::RoundedSin(static_cast<double>(context.worldClock) * static_cast<double>(0.02f));
    const double wide = CursorWidth(context);
    if (turn <= 0.0)
        context.sprites.RotatedQuad(Render::TextureSlot{7}, F32(static_cast<double>(context.mouse.x) + 5.0 * wide),
                                    F32(static_cast<double>(context.mouse.y) + 18.0), F32(24.0 * wide), 24.0f, 45.0f);
    else
        context.sprites.RotatedQuad(Render::TextureSlot{7}, F32(static_cast<double>(context.mouse.x) + 10.0 * wide),
                                    F32(static_cast<double>(context.mouse.y) + 10.0), F32(24.0 * wide), 24.0f, 0.0f);
}

// Without a dialog or a picked item, NPC or object: the chosen one's, the commands', the repair's or the plain cursor.
Core::Expected<void, std::string> DrawTheCursorOverTheWorld(Ui::GameHudContext& context, const ModuleStates& states)
{
    Kernel::WorldState& world = context.world;
    Ui::PanelRegistry panels(world, context.random);
    if (world.Hero().safeZone == 0 && world.SelectedTargets()[2] != -1)
    {
        auto chosen = TheChosenCursor(context, states, panels);
        if (!chosen.HasValue())
            return Core::Unexpected(std::move(chosen).Error());
        DrawTheCursor(context, chosen.Value());
        return {};
    }
    if (panels.IsOpen(Ui::CommandsPanel))
    {
        DrawTheCursor(context, 0x65a);
        return {};
    }
    const std::int32_t repairMode = world.Panels().repairMode;
    if (repairMode == 1)
    {
        DrawTheCursor(context, 7);
        return {};
    }
    if (repairMode == 2)
    {
        DrawTheTurningRepairCursor(context);
        return {};
    }
    DrawTheCursor(context, context.leftDown ? (context.hud.pushCursor == 0 ? 3 : 0xa) : 2);
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheGameCursor(Ui::GameHudContext& context, const ModuleStates& states)
{
    Render::SpriteBatch& sprites = context.sprites;
    Kernel::WorldState& world = context.world;
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    // 0x5ac2ee..0x5ac33a: the talk cursor's frame, ftol(T · 0.01) % 6, in quarters of the texture.
    const std::int32_t frameIndex = Truncate(static_cast<double>(context.worldClock) * static_cast<double>(0.01f)) % 6;
    const float u = frameIndex == 1 || frameIndex == 3 || frameIndex == 5 ? 0.5f : 0.0f;
    const float v = frameIndex == 2 || frameIndex == 3 || frameIndex == 4 ? 0.5f : 0.0f;
    if (world.GameUi().field78abb20 != 0 || Ui::DialogOpen(world.Dialogs()))
    {
        DrawTheCursor(context, 2);
        return {};
    }
    const std::array<std::int32_t, 5>& targets = world.SelectedTargets();
    if (targets[0] != -1)
    {
        DrawTheCursor(context, 5);
        return {};
    }
    if (targets[1] != -1)
    {
        const double wide = CursorWidth(context);
        Quad(sprites, 6, F32(static_cast<double>(context.mouse.x) - 2.0 * wide),
             F32(static_cast<double>(context.mouse.y) - 2.0), F32(24.0 * wide), 24.0f, u, v, 0.5f, 0.5f);
        return {};
    }
    if (targets[3] != -1)
    {
        auto object = TheObjectCursor(world, targets[3]);
        if (!object.HasValue())
            return Core::Unexpected(std::move(object).Error());
        DrawTheCursor(context, object.Value());
        return {};
    }
    return DrawTheCursorOverTheWorld(context, states);
}

bool BarDragonsShown(const Render::ScreenLayout& layout, Ui::BarDragons dragons)
{
    switch (dragons)
    {
    case Ui::BarDragons::Shown:
        return true;
    case Ui::BarDragons::Hidden:
        return false;
    case Ui::BarDragons::Auto:
        break;
    }
    return layout.Transform(Render::Canvas::Hud).offsetX == 0;
}
} // namespace Client::Hud
