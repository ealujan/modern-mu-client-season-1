#include "Ui/CursorDrawing.h"

#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Ui/CursorView.h"
#include "Ui/GameCursor.h"

#include <cstdint>

namespace Client::Ui
{
namespace
{
constexpr float Height = 24.0f;
// 0x5ac6d4: the angle of the turned repair cursor.
constexpr float RepairAngle = 45.0f;
} // namespace

Render::TextureSlot SlotOf(CursorKind kind)
{
    switch (kind)
    {
    case CursorKind::Normal:
        return CursorSlot;
    case CursorKind::Pressed:
        return CursorPushSlot;
    case CursorKind::DoNotMove:
        return Render::TextureSlot{0xa};
    case CursorKind::PickUp:
        return Render::TextureSlot{5};
    case CursorKind::Talk:
        return Render::TextureSlot{6};
    case CursorKind::Lean:
        return Render::TextureSlot{8};
    case CursorKind::Sit:
        return Render::TextureSlot{9};
    case CursorKind::Attack:
        return Render::TextureSlot{4};
    case CursorKind::SiegeAttack:
        return Render::TextureSlot{0x68d};
    case CursorKind::Commands:
        return Render::TextureSlot{0x65a};
    case CursorKind::Repair:
    case CursorKind::RepairTurned:
    case CursorKind::RepairUpright:
        return Render::TextureSlot{7};
    }
    return CursorSlot;
}

Render::OriginalQuad CursorViewQuad(const CursorView& view)
{
    if (view.kind != CursorKind::Talk)
        return Render::ScaledQuad(SlotOf(view.kind), view.left, view.top, view.width, Height);
    // 0x5ac2ee..0x5ac33a: the six frames in quarters of the texture.
    const std::int32_t frame = view.talkFrame;
    const float u = frame == 1 || frame == 3 || frame == 5 ? 0.5f : 0.0f;
    const float v = frame == 2 || frame == 3 || frame == 4 ? 0.5f : 0.0f;
    return Render::ScaledQuad(SlotOf(view.kind), view.left, view.top, view.width, Height, u, v, 0.5f, 0.5f);
}

void DrawCursorView(const CursorView& view, Render::SpriteBatch& sprites)
{
    if (view.kind == CursorKind::RepairTurned || view.kind == CursorKind::RepairUpright)
    {
        const float angle = view.kind == CursorKind::RepairTurned ? RepairAngle : 0.0f;
        sprites.RotatedQuad(SlotOf(view.kind), view.left, view.top, view.width, Height, angle);
        return;
    }
    sprites.Quad(CursorViewQuad(view));
}
} // namespace Client::Ui
