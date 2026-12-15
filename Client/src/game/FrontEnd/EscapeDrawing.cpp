#include "FrontEnd/EscapeDrawing.h"

#include "Core/PixelSize.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginViews.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Button.h"
#include "Ui/GameText.h"
#include "Ui/Widget.h"

#include <cstddef>

namespace Client::FrontEnd
{
namespace
{
// The base of 0x669c70 with slot −1: black with alpha 0x80.
constexpr float BaseAlpha = 128.0f / 255.0f;

bool IsDisabled(Ui::ButtonState state)
{
    return state == Ui::ButtonState::Disabled || state == Ui::ButtonState::CheckedDisabled;
}

bool IsPressed(Ui::ButtonState state)
{
    return state == Ui::ButtonState::Pressed || state == Ui::ButtonState::CheckedPressed;
}
} // namespace

void DrawEscapeWindow(const EscapeView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                      const Ui::TextureSizes& sizes, Core::PixelSize screen)
{
    const Ui::Rect frame{.x = view.left, .y = view.top, .width = EscapeFrameWidth, .height = view.height};
    const EscapeWindowLayout layout = LayoutEscapeFrame(frame);
    sprites.SetBlend(Render::BlendMode::Alpha);
    Ui::DarkenTheWholeScreen(sprites, BaseAlpha);
    sprites.SetColor(Render::Color{});
    for (const Render::UiImage& image : EscapeFrameImages(frame, sizes))
    {
        sprites.Image(image);
    }
    for (std::size_t i = 0; i < view.buttons.size(); ++i)
    {
        const Ui::ButtonView& button = view.buttons[i];
        if (IsDisabled(button.state))
        {
            continue;
        }
        sprites.Image(Ui::ButtonImageOf(EscapeButtonSlot, layout.buttons[i], button.frame, sizes));
        static_cast<void>(Ui::DrawTheButtonLabel(text, screen, layout.buttons[i], Ui::GameBytesOf(button.label),
                                                 IsPressed(button.state), EscapeLabelColors.Of(button.state)));
    }
}
} // namespace Client::FrontEnd
