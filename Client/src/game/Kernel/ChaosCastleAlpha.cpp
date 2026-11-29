#include "Kernel/ChaosCastleAlpha.h"

#include "Maps/MapId.h"
#include "Math/X87.h"

#include <bit>
#include <cstdint>

namespace Client::Kernel
{
float ChaosCastlePoseAlpha(std::int32_t map, std::uint8_t heroByte1a1, float alpha)
{
    constexpr float Fade = std::bit_cast<float>(0x3e19999au);
    if (!Maps::IsChaosCastle(map) || heroByte1a1 == 0)
        return alpha;
    return Math::F32(static_cast<double>(alpha) - static_cast<double>(Fade));
}
} // namespace Client::Kernel
