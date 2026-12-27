#include "support/GuiAudit.h"

#include "Assets/TextureSets.h"
#include "Render/TextureSlot.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <algorithm>
#include <array>
#include <bit>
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
// The login's and the selection's backgrounds (Scenes/LoginScene.cpp, Scenes/CharacterSelectScene.cpp).
constexpr std::array<std::uint16_t, 4> FrontEndBackgrounds{0x15, 0x16, 0x717, 0x718};

[[nodiscard]] bool IsASand(Render::TextureSlot slot)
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
        if (event.kind == FrameEvent::Kind::Quad && !(event.texture && IsASand(*event.texture)))
        {
            found.push_back(std::format("quad {} at {},{}",
                                        event.texture ? name(event.texture) : std::string("without a texture"),
                                        event.vertices[0].x, event.vertices[0].y));
        }
    }
    return found;
}

std::vector<std::string> PortedDrawingOfTheFrontEnd(std::span<const DrawnVertex> afterTheScene)
{
    std::vector<std::string> allowed;
    for (const auto& sand : Assets::SandTextureSet)
        allowed.push_back(std::format("slot {:x}", sand.slot));
    for (const std::uint16_t background : FrontEndBackgrounds)
        allowed.push_back(std::format("slot {:x}", background));
    std::vector<std::string> found;
    // Six vertices a quad.
    for (std::size_t first = 0; first < afterTheScene.size(); first += 6)
    {
        const DrawnVertex& vertex = afterTheScene[first];
        if (std::ranges::find(allowed, vertex.texture) != allowed.end())
            continue;
        found.push_back(std::format("quad {} at {},{}",
                                    vertex.texture.empty() ? std::string("without a texture") : vertex.texture,
                                    std::bit_cast<float>(vertex.bits[0]), std::bit_cast<float>(vertex.bits[1])));
    }
    return found;
}
} // namespace Client::Tests
