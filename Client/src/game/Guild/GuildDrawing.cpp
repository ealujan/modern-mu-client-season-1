#include "Guild/GuildDrawing.h"

#include "Core/Expected.h"
#include "Math/X87.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/IGuildMarks.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Guild/GuildViewFill.h"
#include "Core/Windows1252.h"
#include "Core/Windows1252BestFit.h"
#include "Ui/DialogRows.h"
#include "Ui/DialogView.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"
#include "Render/Frame/ITextDrawer.h"
#include "Kernel/BattleScores.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/ChatInput.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/PanelTimerFrame.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/GuildBattle.h"
#include "Ui/GameUiState.h"
#include "Ui/KitColors.h"
#include "Kernel/GuildDirectory.h"
#include "Tables/TextIndex.h"
#include "Kernel/WindowLayouts.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Guild
{
namespace
{
using Render::BlendMode;
using Render::Text::FontKind;
using Ui::WindowDrawing::DrawText;
using Ui::WindowDrawing::Quad;
using Ui::WindowDrawing::SelectFont;

// 0x5a764e..0x5a7653.
constexpr Render::PackedColor ScoreBackground = Ui::KitColors::HalfBlack;
// 0x5a768a..0x5a76a7: world width · 0.5 (0x6b882c) − 20 (0x6b86d0), in float.
constexpr double HalfOfTheWorld = 0.5;
constexpr double ScoreLeft = 20.0;
// 0x5a76b0..0x5a76d3 and 0x5a7843..0x5a786a: NEG and SBB with the team (0x576796e).
constexpr Render::PackedColor BlueText = Ui::KitColors::Azure;
constexpr Render::PackedColor RedText{0xff003cffu};
// 0x5a76dd..0x5a7706 and 0x5a78c4..0x5a78ed: 0x621b60(0x22, x, y, 8, 8, 0, 0, 1, 1, 1, 1, 0).
// 0x5a785f..0x5a78b8: the rival search, from entry 0 to 1998 (EDI < 0x78a597d).
constexpr std::size_t RivalSearched = Kernel::GuildTableSize - 1;

// 0x6576a0: Message_box1 (0xfb) and Message_box2 (0xfc) of 0x61ccb0, 213 wide at x = 214, with the UVs (0, 0,
// 0.83203125, 0.625) and glColor4f(1, 1, 1, 0.8); the edges of 5 (0x6b87f8) and the rows of 40 (0x6b8bf4) for every 40
// of (height − 10); the rest, (rest · 0.025 (0x6ba1fc)) · 40 high with dv = (rest · 0.025) · 0.625 (0x6baad0).
constexpr std::uint16_t BoxRowSlot = 0xfb;
constexpr std::uint16_t BoxEdgeSlot = 0xfc;
constexpr float BoxX = 214.0f;
constexpr float BoxWidth = 213.0f;
constexpr float BoxEdge = 5.0f;
constexpr float BoxRow = 40.0f;
constexpr std::int32_t BoxRowStep = 40;
constexpr std::int32_t BoxMargin = 10;
constexpr float BoxDu = 0.83203125f;
constexpr float BoxDv = 0.625f;
constexpr float BoxRestScale = 0.025f;
constexpr Render::Color BoxColor{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 0.8f};
constexpr Render::Color White{.red = 1.0f, .green = 1.0f, .blue = 1.0f, .alpha = 1.0f};
// 0x6608c6..0x660968: colors −1 and 0, the rows centered on 0x140 from y + 0x14, 15 (0x6b87bc) apart.
constexpr Render::Text::TextColors DialogColors{.text = Render::PackedColor{0xffffffffu}};
constexpr std::int32_t DialogCenterX = 0x140;
constexpr std::int32_t FirstLineOffset = 0x14;
constexpr float LineStep = 15.0f;
// 0x65ff12..0x65ff9c: the texts 0x65feb0 copies to the buttons (vtable + 0x2c, 0x45b170): Accept or Yes, No, Confirm
// and Cancel.
constexpr std::array<std::size_t, Ui::PanelDialogButtonCount> ButtonTexts{228, 229, 1037, 1038};
// 0x64f1c0, the positions window: 0x6576a0(0x96, −1)'s box, at (0xd6, 0x82 − 0x4b) with a minimum of 40.
constexpr std::int32_t PositionsBoxHeight = 0x96;
constexpr std::int32_t PanelBoxLeft = 0xd6;
constexpr std::int32_t PanelCenterY = 0x82;
constexpr std::int32_t PanelBoxMinimumTop = 40;
constexpr std::int32_t PositionsBoxTop = PanelCenterY - PositionsBoxHeight / 2 < PanelBoxMinimumTop
                                             ? PanelBoxMinimumTop
                                             : PanelCenterY - PositionsBoxHeight / 2;
// 0x64f1f4..0x64f377: the texts centered in _ftol(rx · 170) (0x6b899c): 1311, 1312, 1314 with the name and 1301 or
// 1302, and 1315.
constexpr double PositionsTextBox = 170.0;
constexpr std::size_t AssistantText = 1311;
constexpr std::size_t BattleMasterText = 1312;
constexpr std::size_t PositionsQuestionText = 1314;
constexpr std::size_t AssistantNameText = Tables::Texts::GuildMasterAssistantText;
constexpr std::size_t BattleMasterNameText = Tables::Texts::BattleMasterText;
constexpr std::size_t PositionsHintText = 1315;
// 0x64f37c..0x64f3cb: the global buttons at (x + 0x37, y + 0x75) and (x + 0x6e, y + 0x75), with the texts 0x64f3e0
// gives them (0x45b150).
constexpr std::array<std::size_t, GuildPositionsButtonCount> PositionsButtonTexts{228, 229};

using Math::F32;
using Math::Truncate;

template <std::size_t Size> std::string_view NameOf(const std::array<char, Size>& name)
{
    const auto end = std::ranges::find(name, '\0');
    return {name.data(), static_cast<std::size_t>(end - name.begin())};
}

Core::Expected<std::string_view, std::string> PositionsTextOf(const Ui::GameHudContext& context, std::size_t index,
                                                              std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// 0x5a7870..0x5a78b8: strcmp of each entry's +0xd with the rival; with none, EAX stays at 0 (0x5a78ba).
std::int32_t MarkOf(const GuildState& guild, std::string_view rival)
{
    for (std::size_t index = 0; index < RivalSearched; ++index)
    {
        if (NameOf(guild.table[index].guildName) == rival)
            return static_cast<std::int32_t>(index);
    }
    return 0;
}

// 0x6576a0(height, y): the box from the y it chose (an integer, without float rounding).
void DrawTheDialogBox(Render::SpriteBatch& sprites, std::int32_t height, std::int32_t top)
{
    sprites.SetBlendWithoutAlphaTest();
    sprites.SetColor(BoxColor);
    auto y = static_cast<float>(top);
    Quad(sprites, BoxEdgeSlot, BoxX, y, BoxWidth, BoxEdge, BoxDu, BoxDv);
    // 0x657741..0x657764: (height − 10) / 40 with the signed division's rounding toward 0.
    const std::int32_t rest = height - BoxMargin;
    const std::int32_t rows = rest / BoxRowStep;
    y = F32(static_cast<double>(y) + static_cast<double>(BoxEdge));
    for (std::int32_t row = 0; row < rows; ++row)
    {
        Quad(sprites, BoxRowSlot, BoxX, y, BoxWidth, BoxRow, BoxDu, BoxDv);
        y = F32(static_cast<double>(y) + static_cast<double>(BoxRow));
    }
    if (rest > rows * BoxRowStep)
    {
        const PanelBoxRest last = PanelBoxRestOf(rest - rows * BoxRowStep);
        Quad(sprites, BoxRowSlot, BoxX, y, BoxWidth, last.height, BoxDu, last.dv);
        y = F32(static_cast<double>(last.height) + static_cast<double>(y));
    }
    Quad(sprites, BoxEdgeSlot, BoxX, y, BoxWidth, BoxEdge, BoxDu, BoxDv);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
}
} // namespace

namespace
{
// One side of a score: 0x5f16a0(index, 1)'s slot, then the score and the name, each measured as 0x554180 does.
Core::Expected<void, std::string> FillTheSide(Ui::GameHudContext& context, const GuildState& guild, std::int32_t mark,
                                              std::string_view score, std::string_view name, bool blue,
                                              GuildWarSide& side)
{
    context.hud.textColors.text = blue ? BlueText : RedText;
    auto slot = context.guildMarks->Upload(guild, mark, true);
    if (!slot.HasValue())
        return Core::Unexpected(std::move(slot).Error());
    side.markSource = slot.Value();
    Ui::WindowDrawing::KeepTheMeasure(context, score, 0);
    // 0x5a79b0: 0x5542f0(…, 0, 1, 0) is 0x554180's mode 1 and measures the same as the 0x5a79ba measure that follows.
    Ui::WindowDrawing::KeepTheMeasure(context, name, 0);
    side.score = std::string(score);
    side.name = Core::DecodeWindows1252(name);
    side.kind = blue ? "equipo" : "otro";
    return {};
}

float WarLeftOf(Ui::PanelRegistry& panels)
{
    return static_cast<float>(static_cast<double>(panels.WorldWidth()) * HalfOfTheWorld - ScoreLeft);
}

Core::Expected<void, std::string> FillTheGuildWarScore(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                       const GuildState& guild, const Kernel::BattleScores& scores,
                                                       WarScoreView& view)
{
    Kernel::WorldState& world = context.world;
    const auto heroGuild = static_cast<std::int16_t>(world.Hero().word1f2);
    if (guild.warOn == 0 || heroGuild == Kernel::NoGuildIndex)
        return {};
    if (context.guildMarks == nullptr)
        return Core::Unexpected(std::string("0x5a76d8: la marca del gremio (0x5f16a0) sin la tabla de las marcas"));
    if (heroGuild < 0 || static_cast<std::size_t>(heroGuild) >= Kernel::GuildTableSize)
        return Core::Unexpected(std::format("0x5a77c7: el gremio {} del héroe cae fuera de la tabla", heroGuild));
    view.shown = true;
    view.exactLeft = WarLeftOf(panels);
    view.left = static_cast<std::int32_t>(view.exactLeft);
    SelectFont(context, FontKind::Bold);
    const bool team = guild.warTeam != 0;
    if (auto ours =
            FillTheSide(context, guild, heroGuild, std::format("{}", scores.ours),
                        NameOf(guild.table[static_cast<std::size_t>(heroGuild)].guildName), team, view.sides[0]);
        !ours.HasValue())
        return ours;
    return FillTheSide(context, guild, MarkOf(guild, NameOf(guild.rival)), std::format("{}", scores.theirs),
                       NameOf(guild.rival), !team, view.sides[1]);
}

// 0x5a7a01..0x5a7cbd: the received names look up their marks in the current table, even without a war.
Core::Expected<void, std::string> FillTheSoccerScore(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                     const GuildState& guild, const Kernel::BattleScores& scores,
                                                     WarScoreView& view)
{
    const auto& soccer = context.world.GuildBattle().soccer;
    if (!soccer.active)
        return {};
    if (context.guildMarks == nullptr)
        return Core::Unexpected(std::string("0x5a7a81: la marca de Soccer sin la tabla de las marcas"));
    view.secondScore = true;
    view.soccerExactLeft = WarLeftOf(panels);
    view.soccerLeft = static_cast<std::int32_t>(view.soccerExactLeft);
    SelectFont(context, FontKind::Bold);
    if (auto first = FillTheSide(context, guild, MarkOf(guild, NameOf(soccer.firstName)),
                                 std::format("{}", scores.ours), NameOf(soccer.firstName), false, view.soccer[0]);
        !first.HasValue())
        return first;
    return FillTheSide(context, guild, MarkOf(guild, NameOf(soccer.secondName)), std::format("{}", scores.theirs),
                       NameOf(soccer.secondName), true, view.soccer[1]);
}

// 0x5a7f1c..0x5a8006: both texts use the same world width and the big font; the second is the shadow.
Core::Expected<void, std::string> DrawTheEventTime(Ui::GameHudContext& context)
{
    const auto& battle = context.world.GuildBattle();
    auto& hud = context.hud;
    if (battle.timeValue == 0 || battle.timeValue / 60 > 10)
        return {};
    SelectFont(context, FontKind::BigBold);
    hud.textColors.text = Render::PackedColor{0xff0a0affu};
    hud.textColors.background = Render::PackedColor{};
    const std::size_t index = battle.timeKind == 3 ? 1392 : battle.timeValue % 60 < 10 ? 1390 : 1391;
    auto format = PositionsTextOf(context, index, "0x5a7f9b");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    const std::string text = battle.timeKind == 3
                                 ? Crt::Sprintf(format.Value(), battle.timeValue % 60)
                                 : Crt::Sprintf(format.Value(), battle.timeValue / 60, battle.timeValue % 60);
    if (battle.timeKind == 3 || battle.timeValue < 60)
        hud.textColors.text = Render::PackedColor{0xff0affffu};
    Ui::PanelRegistry panels(context.world, context.random);
    const auto center = panels.WorldWidth() / 2;
    Ui::WindowDrawing::DrawCenteredText(context, center, 350, text);
    hud.textColors.text = Render::PackedColor{0xffffffffu};
    Ui::WindowDrawing::DrawCenteredText(context, center + 1, 351, text);
    SelectFont(context, FontKind::Normal);
    return {};
}

Core::Expected<void, std::string> DrawTheOutcomeLine(Ui::GameHudContext& context, std::int32_t x, std::int32_t y,
                                                     std::size_t index)
{
    auto text = PositionsTextOf(context, index, "0x5a7eb0");
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    DrawText(context, x, y, Crt::Sprintf(text.Value()));
    return {};
}

Core::Expected<void, std::string> DrawTheVerdict(Ui::GameHudContext& context,
                                                 const Kernel::GuildWarOutcomeState& outcome)
{
    auto& hud = context.hud;
    if (outcome.firstScore == outcome.secondScore)
    {
        hud.textColors.text = Render::PackedColor{0xff0affffu};
        if (auto drawn = DrawTheOutcomeLine(context, 285, 235, 1395); !drawn.HasValue())
            return drawn;
        SelectFont(context, FontKind::Normal);
        hud.textColors.text = Render::PackedColor{0xffffffffu};
        return {};
    }
    const bool firstWon = outcome.firstScore > outcome.secondScore;
    hud.textColors.text = Render::PackedColor{0x0a0affffu};
    if (auto drawn = DrawTheOutcomeLine(context, 217, 235, firstWon ? 1396 : 1397); !drawn.HasValue())
        return drawn;
    hud.textColors.text = Render::PackedColor{0xff0a0affu};
    return DrawTheOutcomeLine(context, 388, 235, firstWon ? 1397 : 1396);
}
} // namespace

Core::Expected<void, std::string> DrawTheWarScore(Ui::GameHudContext& context, Ui::PanelRegistry& panels,
                                                  const GuildState& guild, const Kernel::BattleScores& scores)
{
    // Centered on the world, on the screen's top edge: the Hud's top variant (ADR 0031 decision 10).
    const Render::CanvasScope top(context.sprites, Render::Canvas::HudTop);
    context.hud.textColors.background = ScoreBackground;
    WarScoreView view;
    if (auto war = FillTheGuildWarScore(context, panels, guild, scores, view); !war.HasValue())
        return war;
    if (auto soccer = FillTheSoccerScore(context, panels, guild, scores, view); !soccer.HasValue())
        return soccer;
    const GuildViews views{.war = &view};
    // Without a score the document is not shown at all, so the frame has no flush where nothing is drawn.
    if (guild.ports != nullptr && guild.ports->show && (view.shown || view.secondScore))
        guild.ports->show(GuildLayer::War, views);
    // 0x5a76b0 leaves the batch in the normal blend if a score drew, and without blend if none did.
    context.sprites.SetBlend(view.shown || view.secondScore ? Render::BlendMode::Alpha : Render::BlendMode::Opaque);
    return {};
}

Core::Expected<void, std::string> DrawTheEventTimeAndOutcome(Ui::GameHudContext& context)
{
    auto& battle = context.world.GuildBattle();
    auto& hud = context.hud;
    if (auto time = DrawTheEventTime(context); !time.HasValue())
        return time;
    const auto& outcome = battle.guildWarOutcome;
    // 0x5a801e: the strcmp compares only one byte with the empty string, without checking present.
    if (outcome.firstName[0] == '\0')
        return {};
    auto& sprites = context.sprites;
    Quad(sprites, 0xfc, 170, 120, 300, 5, 0.5859375f, 0.625f);
    for (int row = 0; row < 5; ++row)
        Quad(sprites, 0xfb, 170, static_cast<float>(125 + row * 40), 300, 40, 0.83203125f, 0.625f);
    Quad(sprites, 0xfc, 170, 325, 300, 5, 0.5859375f, 0.625f);
    sprites.SetBlend(BlendMode::Additive);
    sprites.SetColor(White);
    SelectFont(context, FontKind::BigBold);
    const auto line = [&](std::int32_t x, std::int32_t y, std::size_t index)
    { return DrawTheOutcomeLine(context, x, y, index); };
    hud.textColors.text = Render::PackedColor{0xfffff0c8u};
    if (auto drawn = line(270, 140, 1393); !drawn.HasValue())
        return drawn;
    hud.textColors.text = Render::PackedColor{0xff0affffu};
    if (auto drawn = line(307, 170, 1394); !drawn.HasValue())
        return drawn;
    hud.textColors.text = Render::PackedColor{0xffffffffu};
    const std::string first(NameOf(outcome.firstName));
    // 0x5767904 follows right after the second name: the sprintf reads its bytes if the zero is missing in the ten.
    std::array<char, 13> secondBytes{};
    std::ranges::copy(outcome.secondName, secondBytes.begin());
    secondBytes[10] = static_cast<char>(outcome.secondScore & 0xffu);
    secondBytes[11] = static_cast<char>(outcome.secondScore >> 8);
    const std::string second(NameOf(secondBytes));
    DrawText(context, 230 - static_cast<std::int32_t>(first.size()) * 5, 170, first);
    DrawText(context, 400 - static_cast<std::int32_t>(second.size()) * 5, 170, second);
    DrawText(context, 215, 195, std::format("({})", outcome.firstScore));
    DrawText(context, 385, 195, std::format("({})", outcome.secondScore));
    if (auto verdict = DrawTheVerdict(context, outcome); !verdict.HasValue())
        return verdict;
    SelectFont(context, FontKind::Normal);
    const bool hover =
        context.mouse.x >= 285 && context.mouse.x < 355 && context.mouse.y >= 280 && context.mouse.y < 300;
    Quad(sprites, hover ? 0xf2 : 0xf1, 285, 280, 70, 20, 0.546875f, 0.625f);
    sprites.SetColor(White);
    sprites.SetBlend(BlendMode::Opaque);
    return {};
}

namespace
{
// The documents' place (or the box's corner and the default layout), written with the corner the step reads a frame
// later (0x6576a0 with 0x96).
void PlaceThePositions(GuildState& guild, GuildPositionsView& view)
{
    GuildPositionsState& positions = guild.positions;
    positions.x = PanelBoxLeft;
    positions.y = PositionsBoxTop;
    view.x = positions.x;
    view.y = positions.y;
    if (guild.ports == nullptr || !guild.ports->place)
        return;
    const GuildViews views{.positions = &view};
    if (const std::optional<GuildPlace> place = guild.ports->place(GuildLayer::Positions, views))
    {
        positions.x = place->x;
        positions.y = place->y;
        positions.layout = place->positions;
        view.x = positions.x;
        view.y = positions.y;
    }
}

Core::Expected<void, std::string> FillThePositionsTexts(Ui::GameHudContext& context, const GuildState& guild,
                                                        GuildPositionsView& view)
{
    const std::int32_t box = BoxOfWidth(context, PositionsTextBox);
    auto assistant = PositionsTextOf(context, AssistantText, "0x64f25c");
    if (!assistant.HasValue())
        return Core::Unexpected(std::move(assistant).Error());
    view.texts[0] = CenteredRun(context, assistant.Value(), box);
    auto battleMaster = PositionsTextOf(context, BattleMasterText, "0x64f2d9");
    if (!battleMaster.HasValue())
        return Core::Unexpected(std::move(battleMaster).Error());
    view.texts[1] = CenteredRun(context, battleMaster.Value(), box);
    // 0x64f2e8..0x64f310: sprintf with 1314, the name from 0x7d535a8 and the position (1301 with 0x40, otherwise 1302).
    auto question = PositionsTextOf(context, PositionsQuestionText, "0x64f30a");
    if (!question.HasValue())
        return Core::Unexpected(std::move(question).Error());
    auto position = PositionsTextOf(
        context, guild.positions.choice == AssistantChoice ? AssistantNameText : BattleMasterNameText, "0x64f2f3");
    if (!position.HasValue())
        return Core::Unexpected(std::move(position).Error());
    view.texts[2] =
        CenteredRun(context, Crt::Sprintf(question.Value(), NameOf(guild.chosenName), position.Value()), box);
    auto hint = PositionsTextOf(context, PositionsHintText, "0x64f36d");
    if (!hint.HasValue())
        return Core::Unexpected(std::move(hint).Error());
    view.texts[3] = CenteredRun(context, hint.Value(), box);
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheGuildPositions(Ui::GameHudContext& context, GuildState& guild)
{
    GuildPositionsState& positions = guild.positions;
    GuildPositionsView view;
    PlaceThePositions(guild, view);
    view.assistantChosen = positions.choice == AssistantChoice;
    view.battleMasterChosen = positions.choice == BattleMasterChoice;
    view.textFont = context.hud.dcFont;
    view.textColors = context.hud.textColors;
    if (auto texts = FillThePositionsTexts(context, guild, view); !texts.HasValue())
        return texts;
    for (std::size_t index = 0; index < positions.buttons.size(); ++index)
    {
        Ui::OldButton& button = positions.buttons[index];
        if (!button.label)
        {
            auto label = PositionsTextOf(context, PositionsButtonTexts[index], "0x64f5f7");
            if (!label.HasValue())
                return Core::Unexpected(std::move(label).Error());
            button.label = std::string(label.Value());
        }
        const Kernel::LayoutBox& place =
            index == GuildPositionsOkButton ? positions.layout.ok : positions.layout.cancel;
        button.base.x = view.x + place.left;
        button.base.y = view.y + place.top;
        button.base.width = place.width;
        button.base.height = place.height;
        (index == GuildPositionsOkButton ? view.ok : view.cancel) = ViewOfTheGuildButton(context, button);
    }
    const GuildViews views{.positions = &view};
    if (guild.ports != nullptr && guild.ports->show)
    {
        guild.ports->show(GuildLayer::Positions, views);
        LeaveTheBatchAfterAButton(context.sprites, view.cancel);
    }
    return {};
}

namespace
{
Core::Expected<void, std::string> LabelTheButtons(const Ui::GameHudContext& context, Ui::PanelDialogState& dialog)
{
    for (std::size_t button = 0; button < dialog.buttons.size(); ++button)
    {
        // 0x65feb0 copies them when it is built, after Text.bmd (0x4b9b9f); MuRet, the first time it draws.
        if (dialog.buttons[button].label)
            continue;
        const std::optional<std::string_view> label = Ui::TextAt(context.texts, ButtonTexts[button]);
        if (!label)
            return Core::Unexpected(
                std::format("0x65ff12: el botón {} del diálogo de los paneles sin el texto {} de Text.bmd", button,
                            ButtonTexts[button]));
        dialog.buttons[button].label = std::string(*label);
    }
    return {};
}

// The box as the view holds it (0x6576a0): whole rows of 40 and a last one of what is left of its height.
void FillThePanelBox(Ui::DialogView& view, std::int32_t height, std::int32_t top)
{
    const std::int32_t rest = height - BoxMargin;
    view.frameTop = top;
    view.frameRows = rest / BoxRowStep;
    view.frameHeight = rest - view.frameRows * BoxRowStep;
}

// 0x6608c6..0x660968: the normal font, the colors and the rows, each centred on its own measure.
void FillTheLines(Ui::GameHudContext& context, const Ui::PanelDialogState& dialog, std::int32_t top,
                  Ui::DialogView& view)
{
    auto y = static_cast<float>(top);
    const std::int32_t count = std::min(dialog.lineCount, static_cast<std::int32_t>(dialog.lines.size()));
    for (std::int32_t line = 0; line < count; ++line)
    {
        const std::string& text = dialog.lines[static_cast<std::size_t>(line)];
        // 0x6608f2..0x66093f: GetTextExtentPoint32A with the DC, cx / rx with _ftol and the signed half.
        const std::int32_t width =
            Render::Text::DesignX(context.text.Measure(context.hud.dcFont, text).width, context.sprites.Screen());
        // 0x5542f0 neither draws an empty one nor measures it (0x77f31b8 is 0x554180's).
        if (!text.empty())
            view.rows.push_back({.text = Core::DecodeWindows1252(text),
                                 .x = DialogCenterX - width / 2,
                                 .y = static_cast<std::int32_t>(y),
                                 .font = std::string(Ui::FontNameOf(context.hud.dcFont)),
                                 .kind = "normal",
                                 .color = context.hud.textColors.text,
                                 .background = context.hud.textColors.background});
        y = F32(static_cast<double>(y) + static_cast<double>(LineStep));
    }
}

Ui::OldWindowDrawContext PanelDrawContextOf(Ui::GameHudContext& context)
{
    return {.sprites = context.sprites,
            .text = context.text,
            .dcFont = context.hud.dcFont,
            .textColors = context.hud.textColors};
}

// 0x66096c..: the EDIT set up with the dialog's settings and given the focus, and what it draws; `y` is the top of its
// background. Returns where the next section starts.
float FillTheTextField(Ui::GameHudContext& context, const Ui::PanelDialogState& dialog, float y, Ui::DialogView& view)
{
    y = F32(static_cast<double>(y) + 7.0);
    Ui::OldEdit& edit = context.world.ChatInput().dialogEdit;
    edit.base.state = Ui::ShownWindow;
    edit.filter = dialog.inputFilter;
    edit.backgroundColor = Render::PackedColor{};
    edit.text.SetLimit(dialog.inputMaxChars);
    edit.base.width = dialog.inputWidth;
    edit.base.height = 14;
    edit.base.x = 325 - dialog.inputWidth / 2;
    edit.base.y = static_cast<std::int32_t>(y);
    Ui::FocusTheDialogField(context.world.ChatInput());
    context.world.GameUi().focusedList = edit.base.id;
    view.fieldShown = true;
    view.field = Ui::ViewOfTheEdit(edit, true, PanelDrawContextOf(context));
    view.fieldX = static_cast<float>(edit.base.x);
    view.fieldY = static_cast<float>(edit.base.y);
    view.fieldWidth = static_cast<float>(edit.base.width);
    view.fieldHeight = static_cast<float>(edit.base.height);
    view.fieldColor = edit.textColor;
    view.fieldBackground = edit.backgroundColor;
    return F32(static_cast<double>(y) + 10.0);
}

void FillTheTimer(const Ui::GameHudContext& context, Ui::PanelDialogState& dialog, float y, Ui::DialogView& view)
{
    const auto frame = Ui::PanelTimerFrameAt(context.tickCount, dialog.timerStart, dialog.timerEnd);
    dialog.elapsedSeconds = frame.elapsedSeconds;
    view.timerShown = true;
    view.timerY = F32(static_cast<double>(y) + 7.0);
    view.timerWidth = frame.width;
    view.timerDu = frame.du;
}

// 0x45b2e0's look of each button of the dialog's flags, with what it leaves of 0x6c8e5c.
void FillTheDialogButtons(Ui::GameHudContext& context, const Ui::PanelDialogState& dialog, const Ui::DialogZones* zones,
                          Ui::DialogView& view)
{
    const Ui::OldWindowDrawContext drawing = PanelDrawContextOf(context);
    const Ui::OldWindowDrawView mouse{.mouseX = context.mouse.x, .mouseY = context.mouse.y};
    const auto add = [&](std::size_t index)
    {
        Ui::OldButtonView shown = Ui::FillTheButton(dialog.buttons[index], drawing, mouse);
        // The mouse lights the button where the document put it.
        const Ui::Rect box = Ui::PanelButtonBox(dialog, index, static_cast<int>(view.buttons.size()), zones);
        shown.mouseOver = box.Contains({context.mouse.x, context.mouse.y});
        if (shown.kind == "normal" || shown.kind == "encima")
            shown.kind = shown.mouseOver ? "encima" : "normal";
        view.buttons.push_back({.art = "ventana",
                                .state = shown.kind,
                                .x = static_cast<float>(shown.left),
                                .y = static_cast<float>(shown.top),
                                .width = static_cast<float>(shown.width),
                                .height = static_cast<float>(shown.height),
                                .label = shown.label,
                                .labelRow = {.text = shown.label,
                                             .x = shown.labelLeft,
                                             .y = shown.labelTop,
                                             .font = std::string(Ui::FontNameOf(context.hud.dcFont)),
                                             .kind = "normal",
                                             .color = context.hud.textColors.text},
                                .zone = static_cast<int>(index),
                                .mouseOver = shown.mouseOver});
    };
    if ((dialog.flags & Ui::PanelDialogOk) != 0)
        add(Ui::PanelOkButton);
    else if ((dialog.flags & Ui::PanelDialogYesNo) != 0)
    {
        add(Ui::PanelOkButton);
        add(Ui::PanelNoButton);
    }
    else if ((dialog.flags & Ui::PanelDialogConfirm) != 0)
    {
        add(Ui::PanelConfirmButton);
        add(Ui::PanelCancelButton);
    }
}

// 0x5542f0: 0x465950, which measures nothing (0x77f31b8 is 0x554180's).
void DrawThePanelRows(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    for (const Ui::DialogRowView& row : view.rows)
    {
        context.text.Draw(row.x, row.y, Core::EncodeWindows1252Xp(row.text).value_or(std::string()),
                          Render::Text::TextStyle{.font = Ui::FontKindOf(row.font),
                                                  .colors = {.text = row.color, .background = row.background}});
    }
}

void DrawThePanelField(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    Quad(context.sprites, 0x10f, view.fieldX - 5.0f, view.fieldY - 7.0f, view.fieldWidth, 18, 0.8828125f, 0.5625f);
    // The drawing paints the text in the EDIT's own ink and writes nothing of the DC's.
    Render::Text::FontKind font = view.field.dcFont;
    Render::Text::TextColors colors{};
    const Ui::OldWindowDrawContext drawing{
        .sprites = context.sprites, .text = context.text, .dcFont = font, .textColors = colors};
    Ui::OldDraw::DrawTheShownEdit(drawing, context.world.ChatInput().dialogEdit, view.field, true);
}

void DrawThePanelTimer(Render::SpriteBatch& sprites, const Ui::DialogView& view)
{
    Quad(sprites, 0x667, 245, view.timerY, 150, 12, 0.78125f, 1);
    sprites.SetBlend(BlendMode::Additive);
    Quad(sprites, 0x668, 241, view.timerY, view.timerWidth, 12, view.timerDu, 1);
    sprites.SetBlend(BlendMode::Opaque);
}

Ui::OldButtonView ButtonViewOf(const Ui::DialogButtonView& button)
{
    return {.shown = true,
            .left = static_cast<std::int32_t>(button.x),
            .top = static_cast<std::int32_t>(button.y),
            .width = static_cast<std::int32_t>(button.width),
            .height = static_cast<std::int32_t>(button.height),
            .label = button.label,
            .labelLeft = button.labelRow.x,
            .labelTop = button.labelRow.y,
            .kind = button.state,
            .mouseOver = button.mouseOver};
}

// The blend and the color that DrawThePanelView leaves for the next piece, when a document shows the view instead: the
// last button's, or else the timer's or the rows'.
void LeaveTheBatchAsThePanelView(Render::SpriteBatch& sprites, const Ui::DialogView& view)
{
    if (!view.buttons.empty())
    {
        LeaveTheBatchAfterAButton(sprites, ButtonViewOf(view.buttons.back()));
        return;
    }
    sprites.SetColor(White);
    sprites.SetBlend(view.timerShown ? BlendMode::Opaque : BlendMode::Alpha);
}
} // namespace

Core::Expected<Ui::DialogView, std::string> FillThePanelDialog(Ui::GameHudContext& context,
                                                               Ui::PanelDialogState& dialog, GuildState& guild)
{
    Ui::DialogView view;
    if (Ui::PanelDialogHandle(dialog) == 0 || dialog.hooks == Ui::PanelDialogHooks::GuildPositions)
        return view;
    if (auto labeled = LabelTheButtons(context, dialog); !labeled.HasValue())
        return Core::Unexpected(std::move(labeled).Error());
    // 0x660856..0x6608a1 and the buttons' 0x45a9d0: the box's corner and the buttons' y.
    const Ui::Point corner = Ui::PlaceThePanelDialog(dialog);
    view.open = true;
    view.layer = Ui::DialogLayer::Panels;
    view.kind = "paneles";
    view.openings = dialog.openings;
    FillThePanelBox(view, dialog.height, corner.y);
    SelectFont(context, FontKind::Normal);
    context.hud.textColors = DialogColors;
    const std::int32_t first = corner.y + FirstLineOffset;
    FillTheLines(context, dialog, first, view);
    float y =
        static_cast<float>(first) +
        LineStep * static_cast<float>(std::clamp(dialog.lineCount, 0, static_cast<std::int32_t>(dialog.lines.size())));
    if ((dialog.flags & Ui::PanelDialogTextField) != 0)
        y = FillTheTextField(context, dialog, y, view);
    if ((dialog.flags & Ui::PanelDialogTimed) != 0)
        FillTheTimer(context, dialog, y, view);
    FillTheDialogButtons(context, dialog, guild.dialogPorts.zones, view);
    return view;
}

PanelBoxRest PanelBoxRestOf(std::int32_t frameHeight)
{
    // The product stays on the x87 and is stored as a float twice; with a small rest, exact.
    const double scaled = static_cast<double>(frameHeight) * static_cast<double>(BoxRestScale);
    return {.height = F32(scaled * static_cast<double>(BoxRow)), .dv = F32(scaled * static_cast<double>(BoxDv))};
}

void DrawThePanelView(Ui::GameHudContext& context, const Ui::DialogView& view)
{
    if (!view.open)
        return;
    Render::SpriteBatch& sprites = context.sprites;
    DrawTheDialogBox(sprites, view.frameRows * BoxRowStep + view.frameHeight + BoxMargin, view.frameTop);
    sprites.SetBlend(BlendMode::Alpha);
    DrawThePanelRows(context, view);
    if (view.fieldShown)
        DrawThePanelField(context, view);
    if (view.timerShown)
        DrawThePanelTimer(sprites, view);
    for (const Ui::DialogButtonView& button : view.buttons)
    {
        Ui::OldDraw::DrawTheShownButton(sprites, context.text, Ui::FontKindOf(button.labelRow.font),
                                        ButtonViewOf(button));
    }
}

Core::Expected<void, std::string> DrawThePanelDialog(Ui::GameHudContext& context, Ui::PanelDialogState& dialog,
                                                     GuildState& guild)
{
    if (Ui::PanelDialogHandle(dialog) == 0)
        return {};
    // 0x660846: +0xc, the own drawing that 0x6602b0 sets, instead of everything.
    if (dialog.hooks == Ui::PanelDialogHooks::GuildPositions)
        return DrawTheGuildPositions(context, guild);
    auto view = FillThePanelDialog(context, dialog, guild);
    if (!view.HasValue())
        return Core::Unexpected(std::move(view).Error());
    if (guild.dialogPorts.show)
    {
        guild.dialogPorts.show(view.Value());
        LeaveTheBatchAsThePanelView(context.sprites, view.Value());
        return {};
    }
    DrawThePanelView(context, view.Value());
    return {};
}
} // namespace Client::Guild
