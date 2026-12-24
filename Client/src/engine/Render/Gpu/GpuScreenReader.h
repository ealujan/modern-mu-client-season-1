#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "GpuApi.h"
#include "Render/Frame/IScreenReader.h"

#include <cstdint>
#include <vector>

// The screenshot read (0x6202e0) on SDL GPU: what the frame drew so far, read back from its color texture.
namespace Client::Render::Gpu
{
class GpuFrameTarget;

class GPU_API GpuScreenReader final : public Frame::IScreenReader
{
public:
    // The frame target and the log outlive it.
    explicit GpuScreenReader(GpuFrameTarget& frame, Core::Log& log);

    // GpuFrameTarget::ReadBack. Empty for a 0 size, as GlScreenReader, and when the read fails, after logging why.
    [[nodiscard]] std::vector<std::uint8_t> ReadTheScreen(Core::PixelSize screen) override;

private:
    GpuFrameTarget* m_frame;
    Core::Log* m_log;
};
} // namespace Client::Render::Gpu
