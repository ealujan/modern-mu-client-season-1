#include "Combat/DamageNumberDrawing.h"

#include "Core/Expected.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Kernel/StepTime.h"
#include "Math/OriginalRotation.h"
#include "Math/X87.h"
#include "Render/Billboard.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Render/TextureSlot.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <format>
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
void DamageGlyph(Render::ModelBatch& batch, const Math::OriginalMatrix& view, const glm::vec3& position, float width,
                 float height, const glm::vec3& light, float alpha, glm::vec2 uv, glm::vec2 extent)
{
    auto state = batch.State();
    state.texture = Render::TextureSlot{1}; // 0x621710: the common digits/miss atlas.
    state.rawTextureName.reset();
    state.space = Render::ModelCoordinateSpace::Eye;
    batch.ApplyOperation(state, Render::ModelStateOperation::Binding);
    const auto corners = Render::MakeBillboardGeometry(view, position, width, height, 0, uv, extent);
    std::array<Render::ModelVertex, 4> vertices{};
    for (std::size_t i = 0; i < vertices.size(); ++i)
        vertices[i] = {corners[i].position, corners[i].uv, {light.x, light.y, light.z, alpha}};
    Quad(batch, vertices);
}

void DamageDigits(Render::ModelBatch& batch, const Kernel::DamageNumberState& number, const Math::OriginalMatrix& view)
{
    const float alpha = F32(static_cast<double>(number.speed) * static_cast<double>(0.4f));
    if (number.number == -1)
    {
        DamageGlyph(batch, view, number.position, 45, 20, number.light, alpha, {0, 0.53125f}, {0.125f, 0.46875f});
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
        DamageGlyph(batch, view, position, number.scale, number.scale, number.light, alpha, {u, 0}, {0.0625f, 0.5f});
        position.x = F32(static_cast<double>(position.x) + advance);
        position.y = F32(static_cast<double>(position.y) + advance);
    }
}
} // namespace

Core::Expected<void, std::string> DrawDamage(Render::ModelBatch& batch,
                                             std::span<const Kernel::DamageNumberState> damage, std::uint8_t mode,
                                             const Math::OriginalMatrix& view)
{
    Blend(batch, Render::ModelBlend::Alpha);
    auto state = batch.State();
    state.depthTest = false;
    batch.ApplyState(state);
    for (const auto& number : damage)
    {
        if (!number.alive)
            continue;
        if (mode == 1 && number.position.z > 350.0f)
            continue;
        if (mode == 2 && !(number.position.z > 300.0f))
            continue;
        DamageDigits(batch, number, view);
    }
    return {};
}
} // namespace Client::Combat
