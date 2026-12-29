#include "support/HeadPresses.h"
#include "support/HudNoticeScenes.h"

#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "support/RecordedBytes.h"
#include "Kernel/ActorState.h"
#include "Kernel/WorldState.h"
#include "Tables/GameData.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <vector>
#include <string_view>
#include <utility>

namespace Client::Tests
{
namespace
{
// The two characters of the bubbles' stretch.
constexpr std::size_t First = 20;
constexpr std::size_t Second = 21;

bool Has(const std::string& line, std::string_view part)
{
    return line.find(part) != std::string::npos;
}

PressFrame Idle(std::string note)
{
    return PressFrame{.note = std::move(note)};
}

// The right click on another's bubble, with the chat open and the hero in the safe zone: the name goes to the
// whisper field and its buffer and 0x19 sounds.
std::string WhisperOf(HudScene& scene)
{
    const Ui::ChatInputState& input = scene.world.ChatInput();
    const auto sound = scene.world.LastSoundId();
    return std::format("whisper='{}' right={} sound={} safe={} open={}",
                       Escaped(RecordedBytes(input.whisper.text.Value())),
                       static_cast<int>(scene.world.GameUi().rightClick), sound ? sound->Value() : -1,
                       static_cast<int>(scene.world.Hero().safeZone), static_cast<int>(scene.world.GameUi().chatOpen));
}

// A right click at (x, y) in the bubbles' reference units, as the game's step (0x557650) takes it.
void RightClickAt(HudScene& scene, Ui::Point at)
{
    scene.mouse = at;
    scene.world.GameUi().rightClick = true;
    const auto stepped =
        Chat::StepTheChatBubbles(scene.world, scene.world.States().chat,
                                 Chat::ChatBubbleStepInput{.mouseX = at.x, .mouseY = at.y, .screen = scene.screen});
    EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
}

Ui::Point InsideBubble(HudScene& scene, std::size_t owner)
{
    for (const Chat::ChatBubble& bubble : scene.world.States().chat.bubbles)
    {
        if (bubble.owner == owner && (bubble.nameTime > 0 || bubble.time1 > 0))
            return Ui::Point{bubble.x + 2, bubble.y + 2};
    }
    ADD_FAILURE() << "no bubble of " << owner;
    return HudAway;
}

} // namespace

std::vector<std::string> PlayThePresses(const PressStretch& stretch, const Tables::GameData& data,
                                        const HudPrepare& prepare)
{
    const Core::PixelSize screen = HudScreens[1];
    HudScene scene(data, screen);
    if (prepare)
        prepare(scene);
    StartTheHudScene(scene);
    std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
    if (stretch.prepare)
        stretch.prepare(scene);
    for (const PressFrame& frame : stretch.frames)
    {
        scene.mouse = HudAway;
        if (frame.press)
            frame.press(scene);
        std::string line = DrawTheHudFrame(scene);
        if (frame.left)
            line += " | " + frame.left(scene);
        for (const std::string& part : frame.reaches)
            EXPECT_TRUE(Has(line, part)) << stretch.name << " / " << frame.note << " did not reach " << part;
        // What the frame drew is its texts; the tooltip's lines stay as the last help wrote them (Q-C597).
        const std::string drawn = line.substr(std::min(line.size(), line.find("texts[")));
        for (const std::string& part : frame.absent)
            EXPECT_FALSE(Has(drawn, part)) << stretch.name << " / " << frame.note << " still draws " << part;
        lines.push_back(std::format("{} | {}", frame.note, line));
    }
    return lines;
}

PressStretch BubblePresses()
{
    PressStretch stretch{.name = "bubbles", .prepare = {}, .frames = {}};
    stretch.prepare = [](HudScene& scene)
    {
        HudWorld world = scene.AsWorld();
        const auto at = [&scene](double x) { return static_cast<int>(scene.screen.width * x); };
        const int y = scene.screen.height / 2;
        MakeAHudTalker(world, First, "Zorzal", at(0.4), y);
        MakeAHudTalker(world, Second, "Hornero", at(0.405), y);
        for (const auto& [slot, name] : {std::pair<std::size_t, std::string_view>{First, "Zorzal"},
                                         std::pair<std::size_t, std::string_view>{Second, "Hornero"}})
        {
            const auto said = Chat::AddChatBubble(
                scene.world, scene.world.States().chat,
                Chat::ChatBubbleMeasure{.measure = scene.tap, .screen = scene.screen, .texts = &*scene.data.text}, name,
                "Hola a todos, vamos a Lorencia ahora mismo", slot, Chat::ChatBubbleMode::Chat);
            EXPECT_TRUE(said.HasValue()) << (said.HasValue() ? "" : said.Error());
        }
        // Hand-written: the chat field open, the hero in the safe zone and in no guild.
        scene.world.GameUi().chatOpen = true;
        scene.world.Hero().safeZone = 1;
        scene.world.Hero().word1f2 = 0xfffe;
    };
    const auto click = [](std::size_t owner)
    { return [owner](HudScene& scene) { RightClickAt(scene, InsideBubble(scene, owner)); }; };
    PressFrame place = Idle("bubbles-placed");
    place.left = WhisperOf;
    place.reaches = {"whisper=''"};
    stretch.frames.push_back(std::move(place));
    // The pair overlaps, so the first one was moved up: its click is where it was moved to, and the second's is
    // where the second stands.
    PressFrame moved{.note = "right-click-the-bubble-the-overlap-moved", .press = click(First), .left = WhisperOf};
    moved.reaches = {"whisper='Zorzal'", "sound=25"};
    stretch.frames.push_back(std::move(moved));
    stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
    PressFrame other{.note = "right-click-the-other-bubble", .press = click(Second), .left = WhisperOf};
    other.reaches = {"whisper='Hornero'"};
    stretch.frames.push_back(std::move(other));
    stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
    // Out of the safe zone a right click does nothing: the whisper field keeps the other's name.
    stretch.frames.push_back(PressFrame{.note = "leave-the-safe-zone",
                                        .press = [](HudScene& scene) { scene.world.Hero().safeZone = 0; },
                                        .left = WhisperOf});
    PressFrame outside{.note = "right-click-outside-the-safe-zone", .press = click(First), .left = WhisperOf};
    outside.reaches = {"whisper='Hornero'"};
    stretch.frames.push_back(std::move(outside));
    stretch.frames.push_back(PressFrame{.note = "idle", .left = WhisperOf});
    return stretch;
}
} // namespace Client::Tests
