#include "Gui/ExactColors.h"

#include "Core/Log.h"
#include "Render/SpriteVertex.h"

#include <cstddef>
#include <span>
#include <vector>

namespace Client::Gui
{
ExactColors::ExactColors(Core::Log& log) : m_log(log) {}

std::vector<Render::Color> ExactColors::For(std::span<const Render::Color> given, std::size_t vertexCount)
{
    if (given.size() == vertexCount)
    {
        return {given.begin(), given.end()};
    }
    if (!given.empty() && !m_warned)
    {
        m_warned = true;
        m_log.Warning("a geometry of {} vertices was given {} exact colors: it is drawn with its bytes", vertexCount,
                      given.size());
    }
    return {};
}
} // namespace Client::Gui
