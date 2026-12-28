#include "Hud/HeroNoticesBatch.h"

#include "Ui/FramePaint.h"
#include "Hud/HeroNoticesView.h"
#include "Render/BlendMode.h"
#include "Ui/HudPrimitives.h"

namespace Client::Hud
{
namespace
{
// 0x5a6af0 ends with its fill's color and no blend.
Ui::FramePaint GaugePaint()
{
    return {.color = Ui::GaugeFillColor(false), .blend = Render::BlendMode::Opaque};
}

void LeaveTheWarnings(const HeroNoticesView& view, Ui::FramePaint& paint)
{
    if (!view.ammo.empty())
        paint.blend = Render::BlendMode::Alpha;
    if (view.helper.shown || view.summon.shown)
        paint = GaugePaint();
    if (view.durability.shown)
        paint = {.color = {}, .blend = Render::BlendMode::Alpha};
}
} // namespace

void LeaveThePaint(HeroNoticeLayer layer, const HeroNoticesView& view, Ui::FramePaint& paint)
{
    if (layer == HeroNoticeLayer::Warnings)
        LeaveTheWarnings(view, paint);
    if (layer == HeroNoticeLayer::Macro && view.macro.shown)
        paint = GaugePaint();
}
} // namespace Client::Hud
