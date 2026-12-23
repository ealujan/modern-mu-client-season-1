#include "Ui/SlidesDrawing.h"

#include "Core/Expected.h"
#include "Core/Windows1252BestFit.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/SlideBanner.h"
#include "Ui/SlidesView.h"

#include <string>

namespace Client::Ui
{
namespace
{
Render::Color Black(int alpha)
{
    return Render::Color{0.0f, 0.0f, 0.0f, static_cast<float>(alpha & 0xff) / 255.0f};
}

// 0x46a5c3..0x46a6b4: 0x620a00(1), the two 1-pixel lines and the band, with 0x621aa0.
void DrawTheStrips(const SlideQueueView& queue, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    for (const SlideStripView* strip : {&queue.above, &queue.below, &queue.band})
    {
        sprites.SetColor(Black(strip->alpha));
        sprites.ColorQuad(0.0f, strip->top, strip->width, strip->height);
    }
    // 0x459ec0: glColor4f(1, 1, 1, 1) and GL_TEXTURE_2D.
    sprites.SetColor(Render::Color{});
    sprites.EnableTexture();
}
} // namespace

void DrawSlidesView(const SlidesView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    for (const SlideQueueView& queue : view.queues)
    {
        DrawTheStrips(queue, sprites);
        if (queue.textShown)
        {
            const auto font = queue.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal;
            // The view's UTF-8 given back as the game's Windows-1252 bytes.
            text.DrawClippedAtLeft(
                queue.clipLeft, queue.top, Core::EncodeWindows1252Xp(queue.text).value_or(std::string()),
                Render::Text::TextStyle{.font = font, .colors = {.text = Render::PackedColor{queue.textColor}}});
        }
        sprites.SetBlend(Render::BlendMode::Opaque);
    }
}

Core::Expected<void, std::string> DrawTheSlides(SlideBanner& banner, const SlideDrawContext& context)
{
    SlidesView view;
    auto filled = FillTheSlides(banner, context, view);
    // What was filled before a queue bailed out (Q-C518) is drawn, as 0x46a540 had drawn it.
    DrawSlidesView(view, context.sprites, context.text);
    return filled;
}
} // namespace Client::Ui
