#include "support/GuiAudit.h"

#include "Assets/TextureSets.h"
#include "Render/TextureSlot.h"
#include "support/GuiParity.h"
#include "support/RecordingFrameTarget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

namespace Client::Tests
{
namespace
{
// The guild war's outcome, still ported until the event notices are documents: its frame (0xfb, 0xfc) and its OK
// button (0xf1, 0xf2) (Guild/GuildDrawing.cpp).
constexpr std::array<std::uint16_t, 4> WarOutcome{0xf1, 0xf2, 0xfb, 0xfc};

// The digits of Crywolf's clock (Ui::DigitsSlot).
constexpr std::uint16_t ClockDigits = 1;

// Crywolf, still ported until it is a document (Events/Crywolf/CrywolfInterfaceDrawing.cpp): the contract's and the
// results' art, the rank, the state, the altars and the clock.
constexpr std::uint16_t FirstCrywolfSlot = 0x6b6;
constexpr std::uint16_t LastCrywolfSlot = 0x6e2;

// The letter portrait's help icon and the empty portrait's logo, not yet in the letter's documents
// (Messenger/LetterPortrait.cpp). The empty portrait's black box has no texture, so a script that draws it fails.
constexpr std::array<std::uint16_t, 2> LetterPortraitArt{0x651, 0x653};

[[nodiscard]] bool Accepted(Render::TextureSlot slot)
{
    const std::uint16_t value = slot.value;
    return std::ranges::any_of(Assets::SandTextureSet, [value](const auto& sand) { return sand.slot == value; }) ||
           std::ranges::find(WarOutcome, value) != WarOutcome.end() ||
           std::ranges::find(LetterPortraitArt, value) != LetterPortraitArt.end() || value == ClockDigits ||
           (value >= FirstCrywolfSlot && value <= LastCrywolfSlot);
}
} // namespace

std::vector<std::string> PortedDrawingAfterTheScene(const RecordedFrame& frame, const TextureNamer& name,
                                                    PortedTexts texts)
{
    std::vector<std::string> found;
    if (!frame.sceneEnd)
        return found;
    for (std::size_t index = *frame.sceneEnd; index < frame.events.size(); ++index)
    {
        const FrameEvent& event = frame.events[index];
        if (event.kind == FrameEvent::Kind::Text && texts == PortedTexts::None)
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
