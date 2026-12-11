#pragma once

#include "Core/PixelSize.h"
#include "EngineApi.h"

#include <array>
#include <cstdint>

// The constants of FSR 1's two passes (Gpu/Shaders/FsrCommon.hlsli), computed as AMD's FsrEasuCon and FsrRcasCon
// compute them on the CPU (ffx_fsr1.h, FidelityFX Super Resolution 1.0, MIT, Copyright (c) 2021 Advanced Micro
// Devices, Inc.). Each value is a float's bits, as the shaders read them.
namespace Client::Render
{
// EASU's con0 to con3, in order, for the whole `input` upscaled to the whole `output`.
[[nodiscard]] ENGINE_API std::array<std::uint32_t, 16> EasuConstants(Core::PixelSize input, Core::PixelSize output);
// RCAS's con: the sharpness `stops` below the strongest (0 is the strongest), as a float and then as two halves.
[[nodiscard]] ENGINE_API std::array<std::uint32_t, 4> RcasConstants(float stops);
} // namespace Client::Render
