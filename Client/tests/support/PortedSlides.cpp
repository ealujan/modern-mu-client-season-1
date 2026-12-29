#include "support/PortedSlides.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace Client::Tests
{
namespace
{
Render::Color Black(int alpha)
{
    return Render::Color{0.0f, 0.0f, 0.0f, static_cast<float>(alpha & 0xff) / 255.0f};
}

// 0x46a5c3..0x46a6b4: 0x620a00(1), the two 1-pixel lines and the band, with 0x621aa0.
void DrawTheStrips(const Ui::SlideQueueView& queue, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (const Ui::SlideStripView* strip : {&queue.above, &queue.below, &queue.band})
    {
        sprites.SetColor(Black(strip->alpha));
        sprites.ColorQuad(0.0f, strip->top, strip->width, strip->height);
    }
    // 0x459ec0: glColor4f(1, 1, 1, 1) and GL_TEXTURE_2D.
    sprites.SetColor(Render::Color{});
    sprites.EnableTexture();
}

// The notice 0x0D of `type` with a text of 600 letters, and the step that moves it into the queue (0x46b7b0).
void SlideALongText(HudWorld& world, int type)
{
    constexpr std::uint32_t Now = 1000;
    const auto speed = static_cast<float>(static_cast<double>(25) * static_cast<double>(0.1f));
    Kernel::HudState& hud = world.world.Hud();
    Ui::ResetTheSlideQueues(hud.slides, Now);
    std::string text;
    while (text.size() < 600)
        text += "Aviso largo del servidor. ";
    Ui::QueueTheSlide(hud.slides, 1, 0, text, type - 10, speed, Render::PackedColor{0xff8cdcffu});
    const auto stepped = Ui::StepTheSlides(
        hud.slides,
        Ui::SlideStepContext{.measure = &world.measure, .dcFont = hud.dcFont, .screen = world.screen, .now = Now});
    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
}

HudState LongBanner(const char* name, int type)
{
    HudState state;
    state.name = name;
    state.layer = HudLayer::Banner;
    // As the recorded clipped states: enough scroll for the start to have passed the left edge at both sizes.
    state.warm = 260;
    state.setUp = [type](HudWorld& world) { SlideALongText(world, type); };
    return state;
}
} // namespace

void DrawThePortedSlides(const Ui::SlidesView& view, HudScene& scene)
{
    const Render::CanvasScope canvas(scene.sprites, Render::Canvas::Hud);
    for (const Ui::SlideQueueView& queue : view.queues)
    {
        DrawTheStrips(queue, scene.sprites);
        if (queue.textShown)
        {
            const auto font = queue.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal;
            // The view's UTF-8 given back as the game's Windows-1252 bytes.
            scene.tap.DrawClippedAtLeft(
                queue.clipLeft, queue.top, Core::EncodeWindows1252Xp(queue.text).value_or(std::string()),
                Render::Text::TextStyle{.font = font, .colors = {.text = Render::PackedColor{queue.textColor}}});
        }
        scene.sprites.SetBlend(Render::BlendMode::Opaque);
    }
}

std::span<const HudState> LongBannerStates()
{
    static const std::vector<HudState> states{LongBanner("banner-long-normal", 10), LongBanner("banner-long-bold", 13)};
    return states;
}
} // namespace Client::Tests
