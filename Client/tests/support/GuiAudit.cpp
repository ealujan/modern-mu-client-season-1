#include "support/GuiAudit.h"

#include "Assets/TextureSets.h"
#include "Render/TextureSlot.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <vector>

namespace Client::Tests
{
namespace
{
[[nodiscard]] bool Accepted(Render::TextureSlot slot)
{
    return std::ranges::any_of(Assets::SandTextureSet, [slot](const auto& sand) { return sand.slot == slot.value; });
}
} // namespace

std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name)
{
    std::vector<std::string> found;
    if (!frame.sceneEnd)
        return found;
    for (std::size_t index = *frame.sceneEnd; index < frame.events.size(); ++index)
    {
        const FrameEvent& event = frame.events[index];
        if (event.kind == FrameEvent::Kind::Text)
        {
            found.push_back(
                std::format("text \"{}\" at {},{}", event.text.text, event.vertices[0].x, event.vertices[0].y));
        }
        if (event.kind == FrameEvent::Kind::Quad && !(event.texture && Accepted(*event.texture)))
        {
            found.push_back(std::format("quad {} at {},{}",
                                        event.texture ? name(event.texture) : std::string("without a texture"),
                                        event.vertices[0].x, event.vertices[0].y));
        }
    }
    return found;
}
} // namespace Client::Tests
