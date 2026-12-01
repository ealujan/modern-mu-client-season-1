#include "Effects/RibbonDrawing.h"

#include "Core/Expected.h"
#include "Kernel/DrawTailState.h"
#include "Kernel/GameTailDrawingPrimitives.h"
#include "Math/X87.h"
#include "Render/ModelBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>

namespace Client::Effects
{
namespace
{
using Kernel::TailDrawing::Blend;
using Kernel::TailDrawing::Quad;
using Math::F32;
} // namespace
Core::Expected<void, std::string> DrawRibbons(Render::ModelBatch& batch, std::span<const Kernel::RibbonState> ribbons)
{
    for (std::size_t index = 0; index < ribbons.size(); ++index)
    {
        const auto& ribbon = ribbons[index];
        if (!ribbon.alive)
            continue;
        if (ribbon.ownerEquipment == nullptr)
            return Core::Unexpected(std::format("0x52e5bc: falta el dueño durable de la cinta {}", index));
        const bool fades = *ribbon.ownerEquipment == 0;
        Blend(batch, fades && ribbon.type <= 3 ? Render::ModelBlend::Additive : Render::ModelBlend::Subtractive);
        if (ribbon.count < 2)
            continue;
        auto state = batch.State();
        constexpr std::int32_t RibbonTexture = 0x5bb;
        constexpr std::int32_t SpecialRibbonTexture = 0x639;
        const auto selector = ribbon.type == 3 ? SpecialRibbonTexture : RibbonTexture + ribbon.type;
        if (selector < 0 || selector >= static_cast<std::int32_t>(Render::OriginalTextureSlotCount))
            return Core::Unexpected(std::format("0x52e5e4: la textura de la cinta {} queda fuera de la tabla", index));
        state.texture = Render::TextureSlot{static_cast<std::uint16_t>(selector)};
        state.rawTextureName.reset();
        batch.ApplyOperation(state, Render::ModelStateOperation::Binding);
        if (ribbon.count > static_cast<std::int32_t>(Kernel::RibbonPointCount))
            return Core::Unexpected(std::format("0x52e603: la cinta {} excede sus 30 puntos", index));
        for (std::int32_t j = 0; j < ribbon.count - 1; ++j)
        {
            const auto at = static_cast<std::size_t>(j);
            const float u = F32(static_cast<double>(j) / ribbon.count);
            const float nextU = F32(static_cast<double>(j + 1) / ribbon.count);
            const double first = fades ? static_cast<double>(ribbon.count - j) / ribbon.count : 1.0;
            const double next = fades ? static_cast<double>(ribbon.count - j - 1) / ribbon.count : 1.0;
            const auto color = [&ribbon](double factor) {
                return Render::Color{F32(factor * ribbon.light.x), F32(factor * ribbon.light.y),
                                     F32(factor * ribbon.light.z), 1};
            };
            Quad(batch, {{{ribbon.first[at], {u, 1}, color(first)},
                          {ribbon.second[at], {u, 0}, color(first)},
                          {ribbon.second[at + 1], {nextU, 0}, color(next)},
                          {ribbon.first[at + 1], {nextU, 1}, color(next)}}});
        }
    }
    return {};
}
} // namespace Client::Effects
