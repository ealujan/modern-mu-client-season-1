// Ported from AMD's FidelityFX Super Resolution 1.0 (ffx_fsr1.h's FsrEasuCon and FsrRcasCon, ffx_a.h's AU1_AH1_AF1,
// https://github.com/GPUOpen-Effects/FidelityFX-FSR).
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and / or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
#include "Render/FsrConstants.h"

#include "Core/PixelSize.h"
#include "Math/X87.h"

#include <array>
#include <cmath>
#include <cstdint>

namespace Client::Render
{
namespace
{
// ffx_a.h's float to half on the CPU: the mantissa is cut, not rounded; past the largest half it is the largest half,
// and under the smallest it is 0.
std::uint32_t HalfBits(float value)
{
    const std::uint32_t bits = Math::Bits(value);
    const std::uint32_t sign = (bits >> 16U) & 0x8000U;
    const int exponent = static_cast<int>((bits >> 23U) & 0xffU) - 127;
    const std::uint32_t mantissa = bits & 0x7fffffU;
    if (exponent < -24)
    {
        return sign;
    }
    if (exponent < -14)
    {
        return sign |
               ((0x400U >> static_cast<unsigned>(-exponent - 14)) + (mantissa >> static_cast<unsigned>(-exponent - 1)));
    }
    if (exponent <= 15)
    {
        return sign | (static_cast<std::uint32_t>(exponent + 15) << 10U) | (mantissa >> 13U);
    }
    return sign | 0x7bffU;
}
} // namespace

std::array<std::uint32_t, 16> EasuConstants(Core::PixelSize input, Core::PixelSize output)
{
    const auto inWidth = static_cast<float>(input.width);
    const auto inHeight = static_cast<float>(input.height);
    const float rcpInWidth = 1.0F / inWidth;
    const float rcpInHeight = 1.0F / inHeight;
    const float rcpOutWidth = 1.0F / static_cast<float>(output.width);
    const float rcpOutHeight = 1.0F / static_cast<float>(output.height);
    return {Math::Bits(inWidth * rcpOutWidth),
            Math::Bits(inHeight * rcpOutHeight),
            Math::Bits(0.5F * inWidth * rcpOutWidth - 0.5F),
            Math::Bits(0.5F * inHeight * rcpOutHeight - 0.5F),
            Math::Bits(rcpInWidth),
            Math::Bits(rcpInHeight),
            Math::Bits(rcpInWidth),
            Math::Bits(-rcpInHeight),
            Math::Bits(-rcpInWidth),
            Math::Bits(2.0F * rcpInHeight),
            Math::Bits(rcpInWidth),
            Math::Bits(2.0F * rcpInHeight),
            Math::Bits(0.0F),
            Math::Bits(4.0F * rcpInHeight),
            Math::Bits(0.0F),
            Math::Bits(0.0F)};
}

std::array<std::uint32_t, 4> RcasConstants(float stops)
{
    const float sharpness = std::exp2(-stops);
    const std::uint32_t half = HalfBits(sharpness);
    return {Math::Bits(sharpness), half | (half << 16U), 0U, 0U};
}
} // namespace Client::Render
