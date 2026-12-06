#include "Kernel/CharacterHead.h"

#include "Crt/CrtRandom.h"
#include "Kernel/StepTime.h"
#include "Math/X87.h"
#include "Math/OriginalAngles.h"

#include <glm/ext/vector_float2.hpp>

namespace Client::Kernel
{
namespace
{
constexpr int SortOneIn = 32;
constexpr int TurnSpan = 128;
constexpr int TurnCenter = 64;
constexpr int NodSpan = 32;
constexpr int NodCenter = 16;
constexpr double Turn = 360.0;                      // 0x6b869c
constexpr double Share = static_cast<double>(0.2f); // 0x6b8854

using Math::F32;
} // namespace

void StepCharacterHead(CharacterHead& head, bool sorts, Crt::CrtRandom& random, const StepTime& time)
{
    // rand() & 0x8000001f with the sign fix-up, C's % 32.
    if (sorts && time.Chance(SortOneIn, random)) // 0x5068fd
    {
        head.target.x = static_cast<float>((random.Next() % TurnSpan) - TurnCenter);
        head.target.y = static_cast<float>((random.Next() % NodSpan) - NodCenter);
        for (int k = 0; k < 2; ++k)
        {
            if (head.target[k] < 0.0f)
            {
                head.target[k] = F32(static_cast<double>(head.target[k]) + Turn);
            }
        }
    }
    for (int k = 0; k < 2; ++k)
    {
        const float step =
            F32(Math::AngleDistance(head.angles[k], head.target[k], true) * time.Approach(Share)); // 0x506988
        head.angles[k] = F32(Math::TurnAngle(head.angles[k], head.target[k], step));
    }
}
} // namespace Client::Kernel
