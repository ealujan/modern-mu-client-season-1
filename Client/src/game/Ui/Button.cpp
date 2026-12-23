#include "Ui/Button.h"

#include "Assets/SceneTextures.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/ButtonQuads.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/Widget.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Ui
{
namespace
{
constexpr int NormalFrame = 0;
} // namespace

Button::Button(Render::TextureSlot slot, int width, int height, std::optional<int> checkedFrame,
               std::optional<int> disabledFrame)
    : m_slot(slot), m_area{.x = 0, .y = 0, .width = width, .height = height}, m_checkedFrame(checkedFrame),
      m_disabledFrame(disabledFrame)
{
}

void Button::SetStateFrames(int pressed, int hover)
{
    m_pressedFrame = pressed;
    m_hoverFrame = hover;
}

void Button::SetEnabled(bool enabled)
{
    m_enabled = enabled;
    if (!enabled)
    {
        m_captured = false;
        m_hover = false;
    }
}

bool Button::Enabled() const
{
    return m_enabled;
}

void Button::MoveTo(Point topLeft)
{
    m_area.x = topLeft.x;
    m_area.y = topLeft.y;
}

void Button::SetArea(Rect area)
{
    m_area = area;
}

Rect Button::Area() const
{
    return m_area;
}

bool Button::Step(const Input::InputState& input, std::optional<Point> mouse, const std::function<void()>& onClick)
{
    m_over = mouse.has_value() && m_area.Contains(*mouse);
    if (!m_enabled)
    {
        m_captured = false;
        m_hover = false;
        return false;
    }
    if (m_over && input.WasPressed(Input::MouseButton::Left))
    {
        m_captured = true;
    }
    bool clicked = false;
    if (input.WasReleased(Input::MouseButton::Left))
    {
        clicked = m_over && m_captured;
        m_captured = false;
    }
    if (clicked && onClick)
    {
        onClick();
    }
    // A click on a checkable one flips it (+0xab), as 0x63c490 does; the window then checks whichever it wants.
    if (clicked && m_checkedFrame.has_value())
    {
        m_checked = !m_checked;
    }
    m_hover = m_over && !m_captured && !input.IsDown(Input::MouseButton::Left);
    return clicked;
}

void Button::SetChecked(bool checked)
{
    m_checked = checked;
}

bool Button::Checked() const
{
    return m_checked;
}

int Button::Frame() const
{
    if (!m_enabled)
    {
        return m_disabledFrame.value_or(NormalFrame);
    }
    if (m_checked && m_checkedFrame.has_value())
    {
        return *m_checkedFrame;
    }
    if (Pressed())
    {
        return m_pressedFrame;
    }
    return m_hover ? m_hoverFrame : NormalFrame;
}

ButtonState Button::State() const
{
    if (!m_enabled)
    {
        return m_checked ? ButtonState::CheckedDisabled : ButtonState::Disabled;
    }
    if (m_checked)
    {
        if (Pressed())
        {
            return ButtonState::CheckedPressed;
        }
        return m_hover ? ButtonState::CheckedHover : ButtonState::Checked;
    }
    if (Pressed())
    {
        return ButtonState::Pressed;
    }
    return m_hover ? ButtonState::Hover : ButtonState::Normal;
}

ButtonView Button::View() const
{
    return ButtonView{.frame = Frame(), .state = State(), .label = Core::DecodeWindows1252(m_label)};
}

Render::PackedColor ButtonColors::Of(ButtonState state) const
{
    switch (state)
    {
    case ButtonState::Normal:
        return normal;
    case ButtonState::Pressed:
        return pressed;
    case ButtonState::Hover:
        return hover;
    case ButtonState::Checked:
        return checkedNormal;
    case ButtonState::CheckedPressed:
        return checkedPressed;
    case ButtonState::CheckedHover:
        return checkedHover;
    case ButtonState::Disabled:
        return disabled;
    case ButtonState::CheckedDisabled:
        return checkedDisabled;
    }
    return normal;
}

bool Button::Pressed() const
{
    return m_enabled && m_over && m_captured;
}

Render::UiImage ButtonImageOf(Render::TextureSlot slot, const Rect& area, int frame, const TextureSizes& sizes)
{
    const Assets::TextureBufferSize buffer = sizes(slot);
    return Render::ButtonImage(slot, area.x, area.y, area.width, area.height, frame, static_cast<float>(buffer.width),
                               static_cast<float>(buffer.height));
}

Render::UiImage Button::Image(const TextureSizes& sizes) const
{
    return ButtonImageOf(m_slot, m_area, Frame(), sizes);
}

void Button::SetLabel(std::string label, ButtonColors colors)
{
    m_label = std::move(label);
    m_colors = colors;
}

std::optional<Render::PackedColor> DrawTheButtonLabel(Render::Frame::ITextDrawer& text, Core::PixelSize screen,
                                                      const Rect& area, std::string_view label, bool pressed,
                                                      Render::PackedColor color)
{
    // Without a screen there is no ratio to divide the y by.
    if (label.empty() || screen.width <= 0 || screen.height <= 0)
    {
        return std::nullopt;
    }
    constexpr Render::Text::FontKind Font = Render::Text::FontKind::OtherFace12;
    const Render::Text::TextExtent extent = text.Measure(Font, label);
    // 0x63c7bf..0x63c7c9: the box, _ftol(right − left) wide, in 0x467060's mode 2: the text at column (width − cx) / 2,
    // with C division.
    const Render::Text::CenteredInBox placed = Render::Text::CenterInBox(area.width, extent.width);
    // 0x63c7e1..0x63c80d.
    const int y = Render::ButtonLabelTop(area.y, area.height, extent.height, pressed, screen);
    // 0x63c812..0x63c82c: the button's x goes to 640 × 480 (_ftol, fdiv by rx and _ftol), and the box starts there.
    text.DrawColumns(Render::Text::DesignX(area.x, screen), y, label,
                     Render::Text::TextStyle{Font, Render::Text::TextColors{.text = color}}, -placed.textColumn,
                     placed.width);
    return color;
}

std::optional<Render::PackedColor> Button::DrawLabel(Render::Frame::ITextDrawer& text, Core::PixelSize screen) const
{
    return DrawTheButtonLabel(text, screen, m_area, m_label, Pressed(), LabelColor());
}

std::optional<Render::PackedColor> Button::LabelColorLeft(Core::PixelSize screen) const
{
    if (m_label.empty() || screen.width <= 0 || screen.height <= 0)
    {
        return std::nullopt;
    }
    return LabelColor();
}

Render::PackedColor Button::LabelColor() const
{
    // 0x63c490 picks the color from the same state as the frame.
    return m_colors.Of(State());
}
} // namespace Client::Ui
