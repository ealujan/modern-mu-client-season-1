#include "Render/ReferenceScreen.h"

#include "Core/PixelSize.h"

#include <bit>
#include <cstdint>

namespace Client::Render
{
namespace
{
static_assert(std::bit_cast<std::uint32_t>(InverseOfReferenceWidth) == 0x3acccccd, "la de 0x6ba070");
static_assert(std::bit_cast<std::uint32_t>(InverseOfReferenceHeight) == 0x3b088889, "la de 0x6ba06c");

// In double it is the x87's math: both products round alike at 53 bits.
float Scale(float value, int size, float inverse)
{
    return static_cast<float>(static_cast<double>(size) * static_cast<double>(value) * static_cast<double>(inverse));
}
} // namespace

float ScaleX(float x, Core::PixelSize screen)
{
    return Scale(x, screen.width, InverseOfReferenceWidth);
}

float ScaleY(float y, Core::PixelSize screen)
{
    return Scale(y, screen.height, InverseOfReferenceHeight);
}

float RatioX(Core::PixelSize screen)
{
    return Scale(1.0f, screen.width, InverseOfReferenceWidth);
}

float RatioY(Core::PixelSize screen)
{
    return Scale(1.0f, screen.height, InverseOfReferenceHeight);
}

double RatioXOrOne(Core::PixelSize screen)
{
    return screen.width > 0 ? static_cast<double>(RatioX(screen)) : 1.0;
}

double RatioYOrOne(Core::PixelSize screen)
{
    return screen.height > 0 ? static_cast<double>(RatioY(screen)) : 1.0;
}
} // namespace Client::Render
