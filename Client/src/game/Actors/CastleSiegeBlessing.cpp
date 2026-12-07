#include "Actors/CastleSiegeBlessing.h"

#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Kernel/ActorState.h"
#include "Models/Cloth.h"
#include "Particles/Particles.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

namespace Client::Actors
{
namespace
{
// 0x6c72c8..0x6c72e7, four float32 pairs of the executable c32bbd5f.
constexpr std::array<std::array<float, 2>, 4> DefenderMarks{
    {{8200, 13000}, {10700, 13000}, {9400, 18200}, {9400, 22700}}};
bool InRange(const Kernel::ActorState& actor, float x, float y)
{
    const double dx = static_cast<double>(x) - actor.position.x;
    const double dy = static_cast<double>(y) - actor.position.y;
    // 0x4295b0 keeps the squares on the x87; unordered enters as C0/C2.
    return !(std::sqrt(dx * dx + dy * dy) > 380.0);
}
} // namespace
Core::Expected<void, std::string> DrawTheCastleBlessing(const Kernel::ActorState& actor, std::uint16_t heroGuildIndex,
                                                        float markX, float markY, const Models::ClothWorld& stepCounter,
                                                        Particles::Particles& particles, Crt::CrtRandom& random)
{
    bool close = false;
    if ((actor.flags78 & 0x40000) != 0)
    {
        for (const auto& point : DefenderMarks)
            if (InRange(actor, point[0], point[1]))
            {
                close = true;
                break;
            }
    }
    else if (markX != 0.0f && !std::isnan(markX) && markY != 0.0f && !std::isnan(markY) &&
             heroGuildIndex == actor.word1f2)
        close = InRange(actor, markX, markY);
    if (!close || Models::ReadTheStepCounterRaw(stepCounter) % 10 != 0) // 0x42de56
        return {};
    const auto emitted = particles.CreateChecked(
        {Particles::SiegeBlessingParticle, actor.position, actor.angles, actor.light, 0, 1.0f}, 0.0f, random);
    if (!emitted.HasValue())
        return Core::Unexpected(std::string("0x42de7f: falla el alta de la bendición638"));
    return {};
}
} // namespace Client::Actors
