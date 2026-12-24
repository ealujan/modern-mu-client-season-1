#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Audio/Playback.h"
#include "Maps/MapId.h"
#include "Ui/ChatInput.h"
#include "Ui/OldWindows.h"
#include "Audio/SoundId.h"
#include "Sound/MapAmbience.h"
#include "Sound/SoundRequests.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace Client::Scenes
{
namespace
{
class RecordingPlayback final : public Audio::IPlayback
{
public:
    void PlaySound(std::int32_t id, std::optional<glm::vec3> origin, bool loop) override
    {
        sounds.push_back(id);
        origins.push_back(origin);
        loops.push_back(loop);
    }
    void StopSound(std::int32_t id, bool rewind) override
    {
        stops.emplace_back(id, rewind);
    }
    void SetEffectsVolume(std::uint8_t level) override
    {
        volume = level;
    }
    void SetListener(glm::vec3, glm::vec3) override {}

    std::vector<std::int32_t> sounds{};
    std::vector<std::optional<glm::vec3>> origins{};
    std::vector<bool> loops{};
    std::vector<std::pair<std::int32_t, bool>> stops{};
    std::optional<std::uint8_t> volume{};
};

TEST(SoundRequestsTest, EachRequestReachesTheDeviceWithTheCatalogsId)
{
    RecordingPlayback playback;
    Sound::SoundRequests requests(&playback);

    requests.Request(Audio::SoundId{0x8b}, glm::vec3{4.0f, 5.0f, 6.0f}, true);
    requests.Stop(Audio::SoundId{0x8b}, false);
    requests.SetEffectsVolume(3);

    EXPECT_EQ(playback.sounds, std::vector<std::int32_t>{0x8b});
    EXPECT_EQ(playback.loops, std::vector<bool>{true});
    EXPECT_EQ(playback.stops, (std::vector<std::pair<std::int32_t, bool>>{{0x8b, false}}));
    EXPECT_EQ(playback.volume, 3);
}

TEST(WorldStateAudioTest, DispatchesEverySoundSynchronouslyInOrder)
{
    RecordingPlayback playback;
    const auto world = std::make_unique<Kernel::WorldState>();
    Sound::SoundRequests requests(&playback);
    world->SoundRequests() = &requests;

    world->RequestSound(Client::Audio::SoundId{0x19});
    world->RequestSound(Client::Audio::SoundId{0x86}, glm::vec3{1.0f, 2.0f, 3.0f}, true);

    EXPECT_EQ(playback.sounds, (std::vector<std::int32_t>{0x19, 0x86}));
    EXPECT_FALSE(playback.origins[0].has_value());
    ASSERT_TRUE(playback.origins[1].has_value());
    EXPECT_EQ(playback.origins[1]->x, 1.0f);
    EXPECT_EQ(playback.origins[1]->y, 2.0f);
    EXPECT_EQ(playback.origins[1]->z, 3.0f);
    EXPECT_EQ(playback.loops, (std::vector<bool>{false, true}));
    EXPECT_EQ(world->LastSoundId(), Client::Audio::SoundId{0x86});
}

TEST(WorldStateAudioTest, UpdatesDiagnosticWithoutAnAudioSink)
{
    const auto world = std::make_unique<Kernel::WorldState>();

    world->RequestSound(Client::Audio::SoundId{0x19});
    world->SetSoundVolume(0);

    EXPECT_EQ(world->LastSoundId(), Client::Audio::SoundId{0x19});
}

TEST(WorldStateAudioTest, ForwardsEffectsVolumeIndependently)
{
    RecordingPlayback playback;
    const auto world = std::make_unique<Kernel::WorldState>();
    Sound::SoundRequests requests(&playback);
    world->SoundRequests() = &requests;

    world->SetSoundVolume(9);

    EXPECT_EQ(playback.volume, 9);
}

TEST(WorldStateAudioTest, TheInnStopsRainAndAtlantisStartsOnlyItsOwnAmbience)
{
    RecordingPlayback playback;
    const auto world = std::make_unique<Kernel::WorldState>();
    Sound::SoundRequests requests(&playback);
    world->SoundRequests() = &requests;
    Crt::CrtRandom random(1);
    world->CurrentMap() = Client::Maps::MapId{0};
    world->HeroCellLayer() = 4;
    Sound::StepTheMapAmbience(*world, random, true);

    EXPECT_TRUE(playback.sounds.empty());
    EXPECT_EQ(playback.stops,
              (std::vector<std::pair<std::int32_t, bool>>{
                  {0, true}, {1, true}, {3, true}, {2, true}, {5, true}, {6, true}, {7, true}, {0x14, true}}));
    playback.stops.clear();
    world->CurrentMap() = Client::Maps::MapId{7};
    Sound::StepTheMapAmbience(*world, random, true);

    EXPECT_EQ(playback.sounds, std::vector<std::int32_t>{6});
    EXPECT_EQ(playback.loops, std::vector<bool>{true});
    EXPECT_EQ(playback.stops, (std::vector<std::pair<std::int32_t, bool>>{
                                  {0, true}, {1, true}, {3, true}, {2, true}, {5, true}, {7, true}, {0x14, true}}));
}

// 0x63869c..0x6388a8: outside the inn (layer 4), Lorencia loops the wind and, while it rains, the rain.
TEST(WorldStateAudioTest, LorenciaLoopsTheRainOnlyWhileItRains)
{
    for (const bool raining : {false, true})
    {
        SCOPED_TRACE(raining);
        RecordingPlayback playback;
        const auto world = std::make_unique<Kernel::WorldState>();
        Sound::SoundRequests requests(&playback);
        world->SoundRequests() = &requests;
        Crt::CrtRandom random(1);
        world->CurrentMap() = Client::Maps::MapId{0};

        Sound::StepTheMapAmbience(*world, random, raining);

        EXPECT_EQ(playback.sounds, raining ? (std::vector<std::int32_t>{0, 1}) : std::vector<std::int32_t>{0});
    }
}

TEST(WorldStateAudioTest, AmbienceDrawsEvenWithoutAnAudioSink)
{
    const auto world = std::make_unique<Kernel::WorldState>();
    Crt::CrtRandom random(1);
    Crt::CrtRandom expected(1);
    world->CurrentMap() = Client::Maps::MapId{3};
    expected.Discard(1);
    Sound::StepTheMapAmbience(*world, random, false);
    EXPECT_EQ(random.State(), expected.State());

    world->CurrentMap() = Client::Maps::MapId{10};
    if (expected.Next() % 100 != 0)
        expected.Discard(1);
    Sound::StepTheMapAmbience(*world, random, false);
    EXPECT_EQ(random.State(), expected.State());
}

TEST(WorldStateAudioTest, RoutesNestedWindowSoundsInOrderAndKeepsProjectionLocal)
{
    RecordingPlayback playback;
    const auto world = std::make_unique<Kernel::WorldState>();
    Sound::SoundRequests requests(&playback);
    world->SoundRequests() = &requests;
    bool leftHeld = false;
    bool leftClick = false;
    bool releasedClick = false;
    std::uint8_t mouseOnUi = 0;
    std::int32_t hovered = 0;
    std::int32_t capture = 0;
    std::int32_t pressedButton = 0;
    Ui::ChatFocus keyboardFocus = Ui::ChatFocus::Game;
    std::int32_t focusedList = 0;
    std::int32_t wheel = 0;
    bool rightClick = false;
    bool doubleClick = false;
    Ui::OldWindowGlobals globals{.leftHeld = leftHeld,
                                 .leftClick = leftClick,
                                 .releasedClick = releasedClick,
                                 .mouseOnUi = mouseOnUi,
                                 .hovered = hovered,
                                 .capture = capture,
                                 .pressedButton = pressedButton,
                                 .keyboardFocus = keyboardFocus,
                                 .sound = world->LastSoundId(),
                                 .focusedList = focusedList,
                                 .wheel = wheel,
                                 .rightClick = rightClick,
                                 .doubleClick = doubleClick,
                                 .soundRequest = [&world](Client::Audio::SoundId sound)
                                 { world->RequestSound(sound); }};

    globals.RequestSound(Client::Audio::SoundId{0x19});
    globals.RequestSound(Client::Audio::SoundId{0x1c});

    EXPECT_EQ(playback.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
    EXPECT_EQ(world->LastSoundId(), Client::Audio::SoundId{0x1c});

    std::optional<Client::Audio::SoundId> projectedSound{};
    Ui::OldWindowGlobals projected{.leftHeld = leftHeld,
                                   .leftClick = leftClick,
                                   .releasedClick = releasedClick,
                                   .mouseOnUi = mouseOnUi,
                                   .hovered = hovered,
                                   .capture = capture,
                                   .pressedButton = pressedButton,
                                   .keyboardFocus = keyboardFocus,
                                   .sound = projectedSound,
                                   .focusedList = focusedList,
                                   .wheel = wheel,
                                   .rightClick = rightClick,
                                   .doubleClick = doubleClick};
    projected.RequestSound(Client::Audio::SoundId{0x86});

    EXPECT_EQ(playback.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
    EXPECT_EQ(projectedSound, Client::Audio::SoundId{0x86});
}

} // namespace
} // namespace Client::Scenes
