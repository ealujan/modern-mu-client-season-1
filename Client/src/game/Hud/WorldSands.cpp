#include "Hud/WorldSands.h"

#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Math/X87.h"
#include "Render/BlendMode.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/OriginalSkewedQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"

#include <cstdint>

namespace Client::Hud
{
namespace
{
using Render::BlendMode;
using Render::Color;

constexpr std::uint16_t SlowSand = 0x5c2;
constexpr std::uint16_t FastSand = 0x5c3;
constexpr Color CrywolfSmoke{0.4f, 0.4f, 0.45f, 1.0f};
constexpr Color SandColor{0.3f, 0.3f, 0.25f, 1.0f};

// 0x622000(slot, 0, 0, 640, 435, ((int) T % 100000) · speed, 0, du, dv): fild of the remainder times the speed in
// float, stored in float.
void DrawSand(Render::SpriteBatch& sprites, float worldClock, std::uint16_t slot, float speed, float du, float dv)
{
    const std::int32_t remainder = Math::Truncate(worldClock) % 100000;
    sprites.SkewedQuad(
        Render::OriginalSkewedQuad{.slot = Render::TextureSlot{slot},
                                   .x = 0.0f,
                                   .y = 0.0f,
                                   .width = 640.0f,
                                   .height = 435.0f,
                                   .u = Math::F32(static_cast<double>(remainder) * static_cast<double>(speed)),
                                   .v = 0.0f,
                                   .du = du,
                                   .dv = dv});
}

// 0x435930 and 0x42b100: the Crywolf and siege smoke, with its color: first the fast one with the normal blend and
// then the slow one, additive.
void DrawSmoke(Render::SpriteBatch& sprites, float worldClock, const Color& color)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(color);
    DrawSand(sprites, worldClock, FastSand, 0.0005f, 3.0f, 2.0f);
    sprites.SetBlend(BlendMode::Additive);
    DrawSand(sprites, worldClock, SlowSand, 0.0002f, 0.3f, 0.3f);
}
} // namespace

void DrawTheSands(Render::SpriteBatch& sprites, const Ui::GameHudContext& context)
{
    const Render::CanvasScope whole(sprites, Render::Canvas::Stretch);
    const Maps::MapId map = context.world.CurrentMap();
    if (map == Maps::TarkanMap)
    {
        // 0x5a7539..0x5a7604: the additive blend draws both.
        sprites.SetBlend(BlendMode::Additive);
        sprites.SetColor(SandColor);
        DrawSand(sprites, context.worldClock, SlowSand, 0.0002f, 0.3f, 0.3f);
        DrawSand(sprites, context.worldClock, FastSand, 0.001f, 3.0f, 2.0f);
    }
    else if (map == Maps::CrywolfMap)
    {
        // 0x5a760e: only once per 0x576353c, which turns it off.
        if (context.crywolfSandOverlay != 1)
            return;
        DrawSmoke(sprites, context.worldClock, CrywolfSmoke);
        context.crywolfSandOverlay = 0;
    }
    else if (map == Maps::CastleSiegeMap && context.world.CastleFlags().siegeActive)
    {
        // 0x42b100, with 0x4294b0.
        DrawSmoke(sprites, context.worldClock, SandColor);
    }
}
} // namespace Client::Hud
