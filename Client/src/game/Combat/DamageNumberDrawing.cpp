#include "Combat/DamageNumberDrawing.h"

#include "Combat/DamageView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Kernel/StepTime.h"
#include "Math/OriginalRotation.h"
#include "Math/X87.h"
#include "Render/Billboard.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Pass3D.h"
#include "Render/ModelFog.h"
#include "Render/ModelVertex.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <glm/ext/vector_float4.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>

namespace Client::Combat
{
namespace
{
using Kernel::TailDrawing::Blend;
using Kernel::TailDrawing::Quad;
using Math::F32;
} // namespace
void StepDamage(std::span<Kernel::DamageNumberState> damage, const Kernel::StepTime& time)
{
    constexpr float SlowDown = 0.3f; // 0x6b89dc
    constexpr float Shrink = 5.0f;   // 0x6b87f8
    for (auto& number : damage)
    {
        if (!number.alive)
            continue;
        if (time.ReferenceStep()) // 0x548f4e
            number.timer = std::bit_cast<std::int32_t>(std::bit_cast<std::uint32_t>(number.timer) - 1u);
        if (number.timer >= 0)
            continue;
        if (number.rise)
            number.position.z = F32(static_cast<double>(number.position.z) + time.Rate(number.speed));     // 0x548f5b
        const double speed = static_cast<double>(number.speed) - static_cast<double>(time.Rate(SlowDown)); // 0x548f64
        number.speed = F32(speed);
        if (!(speed > 0))
            number.alive = false;
        const double scale = static_cast<double>(number.scale) - static_cast<double>(time.Rate(Shrink)); // 0x548f80
        number.scale = F32(scale);
        if (!(scale >= 15))
            number.scale = 15;
    }
}
Core::Expected<void, std::string> DrawDamage(Render::ModelBatch& batch,
                                             std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode)
{
    Blend(batch, Render::ModelBlend::Alpha);
    auto state = batch.State();
    state.depthTest = false;
    batch.ApplyState(state);
    for (std::size_t i = 0; i < damage.size(); ++i)
    {
        const auto& number = damage[i];
        if (!number.alive)
            continue;
        if (mode == 1 && number.position.z > 350.0f)
            continue;
        if (mode == 2 && !(number.position.z > 300.0f))
            continue;
        return Core::Unexpected(std::format("0x548efd: el atlas 0x621710 del número de daño {} no está portado", i));
    }
    return {};
}
namespace
{
// A digit or the word of a miss: the square the draw gives the card, in eye space, and what it shows.
struct DamageSquare
{
    std::array<Render::BillboardCorner, 4> corners;
    std::int32_t digit = 0;
    glm::vec3 light{};
    float alpha = 0.0f;
};

// 0x548f02: the squares of a number, in the order they are drawn.
template <typename Sink>
void SquaresOf(const Kernel::DamageNumberState& number, const Math::OriginalMatrix& view, Sink&& sink)
{
    const float alpha = F32(static_cast<double>(number.speed) * static_cast<double>(0.4f));
    const auto square =
        [&](const glm::vec3& position, float width, float height, std::int32_t digit, glm::vec2 uv, glm::vec2 extent)
    {
        sink(DamageSquare{.corners = Render::MakeBillboardGeometry(view, position, width, height, 0, uv, extent),
                          .digit = digit,
                          .light = number.light,
                          .alpha = alpha});
    };
    if (number.number == -1)
    {
        square(number.position, 45, 20, MissGlyph, {0, 0.53125f}, {0.125f, 0.46875f});
        return;
    }
    std::array<char, 16> text{};
    const auto converted = std::to_chars(text.data(), text.data() + text.size(), number.number);
    const auto length = static_cast<std::size_t>(converted.ptr - text.data());
    const double shift = static_cast<double>(length) * number.scale * 0.125;
    glm::vec3 position = number.position;
    position.x = F32((static_cast<double>(position.x) - static_cast<double>(length) * 5) - shift);
    position.y = F32(static_cast<double>(position.y) - shift);
    const float advance = F32(static_cast<double>(number.scale) * 0.5);
    for (std::size_t i = 0; i < length; ++i)
    {
        const auto digit = static_cast<int>(text[i]) - static_cast<int>('0');
        const float u = F32(static_cast<double>(digit) * 0.0625);
        square(position, number.scale, number.scale, digit, {u, 0}, {0.0625f, 0.5f});
        position.x = F32(static_cast<double>(position.x) + advance);
        position.y = F32(static_cast<double>(position.y) + advance);
    }
}

// The squares of the pool's numbers that the pass of `mode` draws.
template <typename Sink>
void SquaresOfThePool(std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                      const Math::OriginalMatrix& view, Sink&& sink)
{
    for (const auto& number : damage)
    {
        if (!number.alive)
            continue;
        if (mode == 1 && number.position.z > 350.0f)
            continue;
        if (mode == 2 && !(number.position.z > 300.0f))
            continue;
        SquaresOf(number, view, sink);
    }
}

void BeginTheNumbers(Render::ModelBatch& batch)
{
    Blend(batch, Render::ModelBlend::Alpha);
    auto state = batch.State();
    state.depthTest = false;
    batch.ApplyState(state);
}

// Before each square.
void BindTheAtlas(Render::ModelBatch& batch)
{
    auto state = batch.State();
    state.texture = Render::TextureSlot{1}; // 0x621710: the common digits/miss atlas.
    state.space = Render::ModelCoordinateSpace::Eye;
    batch.ApplyOperation(state, Render::ModelStateOperation::Binding);
}

// Where the card puts an eye point, in the area's pixels with y from the top, with its floats. None if it clips it by
// depth: a square's corners have one depth, so it is then clipped whole.
std::optional<glm::vec2> PixelOf(const Render::Pass3D& pass, Core::PixelSize screen, const glm::vec3& eye)
{
    const glm::vec4 clip = pass.projection * glm::vec4(eye, 1.0f);
    if (!(clip.w > 0.0f) || std::abs(clip.z) > clip.w)
        return std::nullopt;
    const float halfWidth = static_cast<float>(pass.viewport.z) * 0.5f;
    const float halfHeight = static_cast<float>(pass.viewport.w) * 0.5f;
    const float x = (clip.x / clip.w) * halfWidth + (static_cast<float>(pass.viewport.x) + halfWidth);
    const float fromTheBottom = (clip.y / clip.w) * halfHeight + (static_cast<float>(pass.viewport.y) + halfHeight);
    return glm::vec2(x, static_cast<float>(screen.height) - fromTheBottom);
}

// What the model shaders make of a square's color: clamped to 0 and 1, then the fog on eye |z| (Render/ModelFog.h).
Render::Color TintOf(const DamageSquare& square, const std::optional<Render::ModelFog>& fog)
{
    const auto clamped = [](float value) { return std::clamp(value, 0.0f, 1.0f); };
    Render::Color tint{clamped(square.light.x), clamped(square.light.y), clamped(square.light.z),
                       clamped(square.alpha)};
    if (!fog)
        return tint;
    const float depth = std::abs(square.corners[0].position.z);
    const float factor = clamped((fog->end - depth) / (fog->end - fog->start));
    tint.red = std::lerp(fog->color.x, tint.red, factor);
    tint.green = std::lerp(fog->color.y, tint.green, factor);
    tint.blue = std::lerp(fog->color.z, tint.blue, factor);
    return tint;
}
} // namespace

Core::Expected<void, std::string> DrawDamage(Render::ModelBatch& batch,
                                             std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                                             const Math::OriginalMatrix& view)
{
    BeginTheNumbers(batch);
    SquaresOfThePool(damage, mode, view,
                     [&batch](const DamageSquare& square)
                     {
                         BindTheAtlas(batch);
                         const glm::vec3& light = square.light;
                         std::array<Render::ModelVertex, 4> vertices{};
                         for (std::size_t i = 0; i < vertices.size(); ++i)
                             vertices[i] = {square.corners[i].position,
                                            square.corners[i].uv,
                                            {light.x, light.y, light.z, square.alpha}};
                         Quad(batch, vertices);
                     });
    return {};
}

DamageView FillTheDamage(Render::ModelBatch& batch, std::span<const Kernel::DamageNumberState> damage,
                         std::uint8_t mode, const Math::OriginalMatrix& view, const Render::Pass3D& pass,
                         Core::PixelSize screen)
{
    DamageView filled;
    BeginTheNumbers(batch);
    SquaresOfThePool(damage, mode, view,
                     [&](const DamageSquare& square)
                     {
                         BindTheAtlas(batch);
                         const auto leftBottom = PixelOf(pass, screen, square.corners[0].position);
                         const auto rightTop = PixelOf(pass, screen, square.corners[2].position);
                         if (!leftBottom || !rightTop)
                             return;
                         filled.glyphs.push_back({.left = leftBottom->x,
                                                  .top = rightTop->y,
                                                  .width = rightTop->x - leftBottom->x,
                                                  .height = leftBottom->y - rightTop->y,
                                                  .digit = square.digit,
                                                  .tint = TintOf(square, batch.Fog())});
                     });
    return filled;
}
} // namespace Client::Combat
