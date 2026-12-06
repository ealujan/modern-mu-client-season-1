#include "Kernel/ChaosCastleAlpha.h"

#include "Kernel/StepTime.h"
#include "Maps/MapId.h"
#include "Math/X87.h"

#include <bit>
#include <cstdint>

namespace Client::Kernel
{
float ChaosCastlePoseAlpha(Maps::MapId map, std::uint8_t heroByte1a1, float alpha, const StepTime& time)
{
    constexpr float Fade = std::bit_cast<float>(0x3e19999au);
    if (!Maps::IsChaosCastle(map) || heroByte1a1 == 0)
        return alpha;
    return Math::F32(static_cast<double>(alpha) - static_cast<double>(time.FrameRate(Fade))); // 0x5ffdff
}
} // namespace Client::Kernel
