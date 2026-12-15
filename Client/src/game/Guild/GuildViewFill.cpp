#include "Guild/GuildViewFill.h"

#include "Core/Windows1252.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Math/X87.h"
#include "Render/ReferenceScreen.h"
#include "Render/Text/TextLayout.h"
#include "Ui/GameHudContext.h"
#include "Ui/KitColors.h"
#include "Ui/OldWindowDraw.h"
#include "Guild/GuildView.h"
#include "Guild/GuildState.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowBase.h"

#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Guild
{
Ui::OldWindowDrawContext OldContextOf(Ui::GameHudContext& context)
{
    return Ui::OldWindowDrawContext{.sprites = context.sprites,
                                    .text = context.text,
                                    .dcFont = context.hud.dcFont,
                                    .textColors = context.hud.textColors};
}

Ui::OldWindowDrawView OldViewOf(const Ui::GameHudContext& context)
{
    return Ui::OldWindowDrawView{.mouseX = context.mouse.x,
                                 .mouseY = context.mouse.y,
                                 .leftClick = context.world.Mouse().pendingClick,
                                 .focusedList = context.world.GameUi().focusedList};
}

GuildText CenteredRun(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box)
{
    if (bytes.empty() && box == 0)
        return {};
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(context.text, context.hud.dcFont, bytes, box);
    return GuildText{
        .text = Core::DecodeWindows1252(bytes), .boxed = true, .column = -placed.textColumn, .width = placed.width};
}

GuildText ColumnRun(Ui::GameHudContext& context, std::string_view bytes, std::int32_t box)
{
    if (box <= 0)
        return GuildText{.text = Core::DecodeWindows1252(bytes)};
    const int measured = context.text.Measure(context.hud.dcFont, bytes.empty() ? std::string_view("0") : bytes).width;
    return GuildText{.text = Core::DecodeWindows1252(bytes),
                     .boxed = true,
                     .column = box < measured ? measured - box : 0,
                     .width = box};
}

std::int32_t BoxOfWidth(const Ui::GameHudContext& context, double design)
{
    return Math::Truncate(static_cast<double>(Render::RatioX(context.sprites.Screen())) * design);
}

Ui::OldButtonView ViewOfTheGuildButton(Ui::GameHudContext& context, const Ui::OldButton& button)
{
    Ui::OldButtonView shown = Ui::ViewOfTheButton(
        button, OldContextOf(context), Ui::OldWindowDrawView{.mouseX = context.mouse.x, .mouseY = context.mouse.y});
    if (button.label)
        context.hud.textColors = Render::Text::TextColors{.text = Ui::KitColors::Pearl};
    shown.label = Core::DecodeWindows1252(shown.label);
    return shown;
}

void LeaveTheBatchAfterAButton(Render::SpriteBatch& sprites, const Ui::OldButtonView& button)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    if (button.kind != "deshabilitado")
        sprites.SetBlend(Render::BlendMode::Opaque);
}

namespace
{
// The list's head (a box, a coloured quad) and its rows, each of which leaves the batch without blend.
void LeaveTheListBatch(Render::SpriteBatch& sprites, bool withRows)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetBlendWithoutAlphaTest();
    if (withRows)
        sprites.SetBlend(Render::BlendMode::Opaque);
}
} // namespace

void LeaveTheGuildWindowBatch(Render::SpriteBatch& sprites, const GuildWindowView& view)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    if (!view.inGuild)
        return;
    // The tabs' lines are coloured quads.
    sprites.SetBlendWithoutAlphaTest();
    switch (view.tab)
    {
    case 0:
        LeaveTheListBatch(sprites, !view.notice.empty());
        LeaveTheBatchAfterAButton(sprites, view.leave);
        return;
    case 1:
        if (view.membersShown)
            LeaveTheListBatch(sprites, !view.members.empty());
        if (view.masterButtonsShown)
            LeaveTheBatchAfterAButton(sprites, view.masterButtons[GuildKickButton]);
        return;
    case 2:
        if (view.noUnion)
            return;
        LeaveTheListBatch(sprites, !view.unions.empty());
        if (view.unionButtonsShown)
            LeaveTheBatchAfterAButton(sprites, view.unionLeave);
        return;
    default:
        return;
    }
}

void LeaveTheSecondGuildWindowBatch(Render::SpriteBatch& sprites, const SecondGuildView& view)
{
    if (view.page != 0)
    {
        LeaveTheBatchAfterAButton(sprites, view.next);
        return;
    }
    LeaveTheBatchAfterAButton(sprites, view.mark);
    if (!view.closeHelpShown)
        return;
    // The help's box and text leave the normal blend and the white.
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
}

bool MouseOverTheClose(const Ui::GameHudContext& context, std::int32_t left, std::int32_t top, std::int32_t size)
{
    const auto x = static_cast<double>(context.mouse.x);
    const auto y = static_cast<double>(context.mouse.y);
    const auto fl = static_cast<double>(static_cast<float>(left));
    const auto ft = static_cast<double>(static_cast<float>(top));
    return fl <= x && x < fl + size && ft <= y && y < ft + size;
}
} // namespace Client::Guild
