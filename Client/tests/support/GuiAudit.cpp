#include "support/GuiAudit.h"

#include "Assets/TextureSets.h"
#include "Render/TextureSlot.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <vector>

namespace Client::Tests
{
namespace
{
[[nodiscard]] bool Accepted(Render::TextureSlot slot, std::span<const std::uint16_t> ofTheScript)
{
    return std::ranges::find(ofTheScript, slot.value) != ofTheScript.end() ||
           std::ranges::any_of(Assets::SandTextureSet, [slot](const auto& sand) { return sand.slot == slot.value; });
}
} // namespace

std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name,
                                                    std::span<const std::uint16_t> ofTheScript)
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
        if (event.kind == FrameEvent::Kind::Quad && !(event.texture && Accepted(*event.texture, ofTheScript)))
        {
            found.push_back(std::format("quad {} at {},{}",
                                        event.texture ? name(event.texture) : std::string("without a texture"),
                                        event.vertices[0].x, event.vertices[0].y));
        }
    }
    return found;
}
} // namespace Client::Tests
