#include "Render/Gpu/GpuScreenReader.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Render/Gpu/GpuFrameTarget.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace Client::Render::Gpu
{
GpuScreenReader::GpuScreenReader(GpuFrameTarget& frame, Core::Log& log) : m_frame(&frame), m_log(&log) {}

std::vector<std::uint8_t> GpuScreenReader::ReadTheScreen(Core::PixelSize screen)
{
    if (screen.width <= 0 || screen.height <= 0)
        return {};
    auto pixels = m_frame->ReadBack(screen);
    if (!pixels.HasValue())
    {
        m_log->Error("no se pudo leer la pantalla: {}", pixels.Error());
        return {};
    }
    return std::move(pixels).Value();
}
} // namespace Client::Render::Gpu
