#include "Render/DigitQuads.h"

#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

#include <string>

namespace Client::Render
{
namespace
{
// 0x6218f0's constants: 0.5 (0x6b882c), 0.7 as float (0x6b8a5c) and 1/16 (0x6b8850).
constexpr double Half = Math::HalfAsDouble;
constexpr float DigitAdvance = 0.7f;
constexpr float DigitU = 0.0625f;
constexpr float DigitV = 0.5f;

using Math::F32;
} // namespace

float DrawDigits(SpriteBatch& sprites, TextureSlot digits, float x, float y, int number, float width, float height)
{
    const std::string text = std::to_string(number);
    const auto length = static_cast<int>(text.size());
    // 0x62191e..0x62192f: fild len, fmul w, fmul 0.5, fsubr x and fstp.
    float at = F32(static_cast<double>(x) - static_cast<double>(length) * static_cast<double>(width) * Half);
    if (length <= 0)
    {
        return at;
    }
    // 0x621934..0x621941: w · 0.7 as float, once.
    const float advance = F32(static_cast<double>(width) * static_cast<double>(DigitAdvance));
    for (const char digit : text)
    {
        const int index = static_cast<int>(digit) - static_cast<int>('0');
        sprites.Quad(OriginalQuad{.slot = digits,
                                  .x = at,
                                  .y = y,
                                  .width = width,
                                  .height = height,
                                  .u = F32(static_cast<double>(index) * static_cast<double>(DigitU)),
                                  .v = 0.0f,
                                  .du = DigitU,
                                  .dv = DigitV,
                                  .scaleSize = true,
                                  .scalePosition = true,
                                  .alpha = 0.0f});
        at = F32(static_cast<double>(advance) + static_cast<double>(at));
    }
    return at;
}
} // namespace Client::Render
