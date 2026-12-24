#include "Social/GameSocialDrawing.h"

#include "Core/Expected.h"
#include "Core/Windows1252.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteVertex.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Kernel/WorldState.h"
#include "Social/DuelView.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Kernel/DuelState.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Social
{
namespace
{
using Render::Text::FontKind;
using Ui::WindowDrawing::SelectFont;

// 0x5f3a55..0x5f3b26: the mouse over the buttons, in the step's boxes (0x5ebca0).
constexpr std::int32_t YesLeft = 0xed;
constexpr std::int32_t YesRight = 0x133;
constexpr std::int32_t NoLeft = 0x14c;
constexpr std::int32_t NoRight = 0x192;
constexpr std::int32_t ButtonTop = 0xfa;
constexpr std::int32_t ButtonBottom = 0x10f;
// Text.bmd 910 and 911 (0x76ffc44 and 0x76ffd70).
constexpr std::size_t FirstRequestText = 910;
constexpr std::size_t SecondRequestText = 911;

std::string_view NameView(std::span<const std::byte> name)
{
    const auto end = std::ranges::find(name, std::byte{0});
    return {reinterpret_cast<const char*>(name.data()), static_cast<std::size_t>(end - name.begin())};
}

void SetTextColor(Ui::GameHudContext& context, Render::PackedColor color)
{
    context.hud.textColors.text = color;
}

// One text of the score: its color in the DC, the world's width (0x5bb8d0, with its queries and its rand()) for its x
// and the measure.
void NoteAScoreText(Ui::GameHudContext& context, Ui::PanelRegistry& panels, Render::PackedColor color,
                    std::string_view text)
{
    SetTextColor(context, color);
    static_cast<void>(panels.WorldWidth());
    Ui::WindowDrawing::KeepTheMeasure(context, text, 0);
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(context.texts, index);
    if (!text)
        return Core::Unexpected(std::format("0x5f3ac7: sin el texto {} de Text.bmd", index));
    return *text;
}

// The mouse over a button: the document's zone, or today's rectangle.
bool OverTheButton(const Ui::GameHudContext& context, const DuelPorts* ports, std::string_view zone, std::int32_t left,
                   std::int32_t right)
{
    if (ports != nullptr && ports->inZone)
        return ports->inZone(zone);
    const Ui::Point mouse = context.mouse;
    return mouse.x >= left && mouse.x < right && mouse.y >= ButtonTop && mouse.y < ButtonBottom;
}
// 0x5a6cc0 with the duel on: half the world's width, the names and the points, with the eight width calls of the
// texts' x's in their order.
void FillTheDuelScore(Ui::GameHudContext& context, Ui::PanelRegistry& panels, DuelScoreView& score)
{
    const Kernel::DuelState& duel = context.world.Duel();
    score.shown = true;
    // 0x5a6cd6..0x5a6ce8: the half with CDQ and SAR, toward 0.
    score.center = static_cast<float>(panels.WorldWidth() / 2);
    const std::string_view hero = NameView(context.world.Hero().name);
    const std::string_view rival = NameView(duel.rivalName);
    score.heroName = Core::DecodeWindows1252(hero);
    score.rivalName = Core::DecodeWindows1252(rival);
    score.heroScore = duel.ownScore;
    score.rivalScore = duel.rivalScore;
    // 0x5a6dd8..0x5a6e02: sprintf("%d") of the two scores.
    const std::string ownPoints = std::format("{}", duel.ownScore);
    const std::string rivalPoints = std::format("{}", duel.rivalScore);
    SelectFont(context, FontKind::BigBold);
    context.hud.textColors.background = Render::PackedColor{};
    NoteAScoreText(context, panels, DuelText::Shadow, hero);
    NoteAScoreText(context, panels, DuelText::Hero, hero);
    NoteAScoreText(context, panels, DuelText::Versus, "vs");
    NoteAScoreText(context, panels, DuelText::Shadow, rival);
    NoteAScoreText(context, panels, DuelText::Rival, rival);
    SelectFont(context, FontKind::Normal);
    NoteAScoreText(context, panels, DuelText::Hero, ownPoints);
    NoteAScoreText(context, panels, DuelText::Rival, rivalPoints);
}
} // namespace

void DrawTheDuelScore(Ui::GameHudContext& context, Ui::PanelRegistry& panels, const DuelPorts* ports)
{
    const Kernel::DuelState& duel = context.world.Duel();
    DuelView view;
    if (duel.active == 0)
    {
        if (ports != nullptr && ports->show)
            ports->show(DuelLayer::Score, view);
        return;
    }
    Render::SpriteBatch& sprites = context.sprites;
    // Centered on the world, on the screen's top edge: the Hud's top variant (ADR 0031 decision 10).
    const Render::CanvasScope top(sprites, Render::Canvas::HudTop);
    FillTheDuelScore(context, panels, view.score);
    // 0x5a6fa8: the score leaves the batch in white, without blend.
    sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
    sprites.SetBlend(Render::BlendMode::Opaque);
    if (ports != nullptr && ports->show)
        ports->show(DuelLayer::Score, view);
}

Core::Expected<void, std::string> DrawTheDuelRequest(Ui::GameHudContext& context, const DuelPorts* ports)
{
    DuelView view;
    if (context.world.GameUi().field78abad9 != 0)
    {
        auto first = TextOf(context, FirstRequestText);
        if (!first.HasValue())
            return Core::Unexpected(std::move(first).Error());
        auto second = TextOf(context, SecondRequestText);
        if (!second.HasValue())
            return Core::Unexpected(std::move(second).Error());
        DuelRequestView& request = view.request;
        request.shown = true;
        request.yesHovered = OverTheButton(context, ports, "si", YesLeft, YesRight);
        request.noHovered = OverTheButton(context, ports, "no", NoLeft, NoRight);
        // 0x5f3a3d..0x5f3ab0: sprintf("[%s]") with the rival's name (0x78abae0).
        const std::string name = std::format("[{}]", NameView(context.world.Duel().rivalName));
        request.name = Core::DecodeWindows1252(name);
        request.lines = {Core::DecodeWindows1252(first.Value()), Core::DecodeWindows1252(second.Value())};
        SelectFont(context, FontKind::BigBold);
        context.hud.textColors.background = Render::PackedColor{};
        SetTextColor(context, DuelText::Shadow);
        Ui::WindowDrawing::KeepTheMeasure(context, name, 0);
        SetTextColor(context, DuelText::RequestName);
        Ui::WindowDrawing::KeepTheMeasure(context, name, 0);
        SelectFont(context, FontKind::Bold);
        SetTextColor(context, DuelText::Shadow);
        Ui::WindowDrawing::KeepTheMeasure(context, first.Value(), 0);
        Ui::WindowDrawing::KeepTheMeasure(context, second.Value(), 0);
        SetTextColor(context, DuelText::Request);
        Ui::WindowDrawing::KeepTheMeasure(context, first.Value(), 0);
        Ui::WindowDrawing::KeepTheMeasure(context, second.Value(), 0);
    }
    if (view.request.shown)
    {
        // 0x5f3b26: the request leaves the batch in white, without blend.
        context.sprites.SetColor(Render::Color{1.0f, 1.0f, 1.0f, 1.0f});
        context.sprites.SetBlend(Render::BlendMode::Opaque);
    }
    if (ports != nullptr && ports->show)
        ports->show(DuelLayer::Request, view);
    return {};
}
} // namespace Client::Social
