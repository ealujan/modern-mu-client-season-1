#include "Ui/GameCursor.h"

#include "Core/PixelPoint.h"
#include "Core/PixelSize.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/OriginalQuad.h"
#include "Render/ScreenLayout.h"
#include "Render/ReferenceScreen.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/CursorDrawing.h"
#include "Ui/CursorView.h"
#include "Ui/Widget.h"

#include <glm/ext/vector_float2.hpp>

#include <cmath>
#include <cstdint>
#include <string_view>

namespace Client::Ui
{
namespace
{
// The low 16 bits of `value`'s pixel, like the lParam's LOWORD or HIWORD. SDL sends no pixel outside int32; it is
// clamped before the cast, which would be undefined with one.
std::uint32_t LowWordOf(float value)
{
    if (!std::isfinite(value))
    {
        return 0;
    }
    constexpr double Lowest = -2147483648.0;
    constexpr double Highest = 2147483647.0;
    const double pixel = std::floor(static_cast<double>(value));
    const double bounded = pixel < Lowest ? Lowest : (pixel > Highest ? Highest : pixel);
    return static_cast<std::uint32_t>(static_cast<std::int32_t>(bounded)) & 0xffffU;
}
} // namespace

Point MouseInReferenceUnits(const Input::InputState& input, Core::PixelSize screen)
{
    const std::uint32_t x = LowWordOf(input.MouseX());
    const std::uint32_t y = LowWordOf(input.MouseY());
    if (screen.width <= 0 || screen.height <= 0)
    {
        return Point{};
    }
    return Point{static_cast<int>(Render::ReferenceFromPixelsX(x, screen)),
                 static_cast<int>(Render::ReferenceFromPixelsY(y, screen))};
}

Point MouseInReferenceUnits(const Input::InputState& input, const Render::ScreenLayout& layout, Render::Canvas canvas)
{
    const Render::CanvasTransform transform = layout.Transform(canvas);
    if (transform.canvas == Render::Canvas::Stretch || transform.canvas == Render::Canvas::Projected)
        return MouseInReferenceUnits(input, layout.Screen());
    return MouseInReferenceUnits(input, transform);
}

Point MouseInReferenceUnits(const Input::InputState& input, const Render::CanvasTransform& transform)
{
    // An empty canvas area (an empty screen) would divide by zero: it places nothing.
    if (transform.area.width <= 0 || transform.area.height <= 0)
    {
        return Point{};
    }
    const glm::vec2 reference = transform.ToReference(
        {static_cast<float>(LowWordOf(input.MouseX())), static_cast<float>(LowWordOf(input.MouseY()))});
    return Point{static_cast<int>(std::floor(reference.x)), static_cast<int>(std::floor(reference.y))};
}

Core::PixelPoint MousePixelOverTheWorld(const Input::InputState& input)
{
    return {static_cast<int>(LowWordOf(input.MouseX())), static_cast<int>(LowWordOf(input.MouseY()))};
}

std::string_view WordOf(CursorKind kind)
{
    switch (kind)
    {
    case CursorKind::Normal:
        return "normal";
    case CursorKind::Pressed:
        return "apretado";
    case CursorKind::DoNotMove:
        return "no-mover";
    case CursorKind::PickUp:
        return "recoger";
    case CursorKind::Talk:
        return "hablar";
    case CursorKind::Lean:
        return "apoyarse";
    case CursorKind::Sit:
        return "sentarse";
    case CursorKind::Attack:
        return "atacar";
    case CursorKind::SiegeAttack:
        return "atacar-asedio";
    case CursorKind::Commands:
        return "comandos";
    case CursorKind::Repair:
        return "reparar";
    case CursorKind::RepairTurned:
        return "reparar-girado";
    case CursorKind::RepairUpright:
        return "reparar-derecho";
    }
    return "normal";
}

CursorView CursorViewAt(CursorKind kind, Point mouse, float widthScale)
{
    // 0x41c00000 and the 2.0 at 0x6b8818, subtracted on the x87 and stored as float: exact with these integers (and
    // with a width scale of 1).
    constexpr float Size = 24.0f;
    constexpr float HotSpot = 2.0f;
    return CursorView{.kind = kind,
                      .left = static_cast<float>(mouse.x) - HotSpot * widthScale,
                      .top = static_cast<float>(mouse.y) - HotSpot,
                      .width = Size * widthScale};
}

CursorView FrontEndCursorOf(const Input::InputState& input, Core::PixelSize screen)
{
    const CursorKind kind = input.IsDown(Input::MouseButton::Left) ? CursorKind::Pressed : CursorKind::Normal;
    return CursorViewAt(kind, MouseInReferenceUnits(input, screen), CursorWidthScale(screen));
}

Render::OriginalQuad CursorQuad(Point mouse, bool leftDown, float widthScale)
{
    const CursorKind kind = leftDown ? CursorKind::Pressed : CursorKind::Normal;
    return CursorViewQuad(CursorViewAt(kind, mouse, widthScale));
}

float CursorWidthScale(Core::PixelSize screen)
{
    if (screen.width <= 0 || screen.height <= 0)
        return 1.0f;
    return static_cast<float>(static_cast<double>(screen.height) * 640.0 / (static_cast<double>(screen.width) * 480.0));
}

void DrawGameCursor(Render::SpriteBatch& sprites, const Input::InputState& input, Core::PixelSize screen)
{
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.SetColor(Render::Color{});
    DrawCursorView(FrontEndCursorOf(input, screen), sprites);
}
} // namespace Client::Ui
