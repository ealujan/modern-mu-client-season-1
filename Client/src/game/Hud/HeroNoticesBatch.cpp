#include "Hud/HeroNoticesBatch.h"

#include "Hud/HeroNoticesView.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/HudPrimitives.h"

namespace Client::Hud
{
namespace
{
// 0x5a6af0 ends with its fill's colour, no blend (0x620980: no alpha test, texture on).
void LeaveAGauge(Render::SpriteBatch& sprites)
{
    sprites.SetColor(Ui::GaugeFillColor(false));
    sprites.SetBlend(Render::BlendMode::Opaque);
}

void LeaveTheWarnings(const HeroNoticesView& view, Render::SpriteBatch& sprites)
{
    if (!view.ammo.empty())
        sprites.SetBlend(Render::BlendMode::Alpha);
    if (view.helper.shown || view.summon.shown)
        LeaveAGauge(sprites);
    if (!view.durability.shown)
        return;
    sprites.SetColor(Render::Color{});
    sprites.SetBlend(Render::BlendMode::Alpha);
}
} // namespace

void LeaveTheNoticesBatch(HeroNoticeLayer layer, const HeroNoticesView& view, Render::SpriteBatch& sprites)
{
    switch (layer)
    {
    case HeroNoticeLayer::Icons:
        break;
    case HeroNoticeLayer::Warnings:
        LeaveTheWarnings(view, sprites);
        break;
    case HeroNoticeLayer::Macro:
        if (view.macro.shown)
            LeaveAGauge(sprites);
        break;
    }
}
} // namespace Client::Hud
