#include "Gui/WorldOptions.h"

#include "Audio/SoundId.h"
#include "Chat/ChatRuntime.h"
#include "Gui/ClientSettings.h"
#include "Gui/ModernGraphics.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Kernel/ISoundRequests.h"
#include "Kernel/WorldState.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "Ui/GameUiState.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <cstdint>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Where the scenes keep the game options the panel changes: the world's UI and the chat in the game, options kept
// apart in the selection; and the client's own settings, through IClientSettings.
namespace Client::GameGui
{
namespace
{
using Kind = OptionsEvent::Kind;

class RecordingSounds final : public Kernel::ISoundRequests
{
public:
    void Request(Audio::SoundId /*id*/, std::optional<glm::vec3> /*origin*/, bool /*loop*/) override {}
    void Stop(Audio::SoundId /*id*/, bool /*rewind*/) override {}
    void SetEffectsVolume(std::uint8_t level) override
    {
        volumes.push_back(level);
    }

    std::vector<std::uint8_t> volumes;
};

// Writes down the live calls.
class RecordingSettings final : public IClientSettings
{
public:
    [[nodiscard]] std::vector<Platform::Resolution> Sizes() const override
    {
        return {};
    }
    void Fill(OptionsView& /*view*/) const override {}
    void SetVSync(bool on) override
    {
        calls.push_back(std::format("SetVSync({})", on));
    }
    void SetFpsLimit(int fps) override
    {
        calls.push_back(std::format("SetFpsLimit({})", fps));
    }
    void SetSceneScale(int renderScale, int sharpness) override
    {
        calls.push_back(std::format("SetSceneScale({}, {})", renderScale, sharpness));
    }
    bool SetModernGraphics(const ModernGraphics& graphics) override
    {
        calls.push_back(std::format("SetModernGraphics({})", graphics.on));
        return graphicsLive;
    }
    bool SetSounds(bool on) override
    {
        calls.push_back(std::format("SetSounds({})", on));
        return audioLive;
    }
    bool SetMusic(bool on) override
    {
        calls.push_back(std::format("SetMusic({})", on));
        return audioLive;
    }
    bool TakesModernGraphicsNow(bool /*on*/) const override
    {
        return graphicsLive;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return soundsLive;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return musicLive;
    }
    ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override
    {
        calls.push_back(std::format("SetScreen({} x {}, {})", size.width, size.height, displayMode));
        return screenAnswer;
    }
    void SetInterfaceSize(int percent) override
    {
        calls.push_back(std::format("SetInterfaceSize({})", percent));
    }
    void SetLanguage(int language) override
    {
        calls.push_back(std::format("SetLanguage({})", language));
    }
    void Save(const OptionsView& /*view*/, std::span<const SettingChange> /*changes*/) override {}

    std::vector<std::string> calls;
    // What SetSounds and SetMusic answer.
    bool audioLive = true;
    // What TakesSoundsNow and TakesMusicNow answer, each from its own state.
    bool soundsLive = true;
    bool musicLive = true;
    // What SetModernGraphics and TakesModernGraphicsNow answer.
    bool graphicsLive = true;
    // What SetScreen answers.
    ScreenAnswer screenAnswer = ScreenAnswer::Changed;
};

// A WorldState on the stack overflows MSVC's Debug stack.
class WorldOptionsTest : public ::testing::Test
{
protected:
    std::unique_ptr<Kernel::WorldState> m_world = std::make_unique<Kernel::WorldState>();
    Chat::ChatRuntime m_chat;
    RecordingSettings m_settings;
};

// 0x6446e0: the globals the old windows were armed with.
TEST_F(WorldOptionsTest, TheSettingsAreTheWorldsAndTheChatsGlobals)
{
    m_world->GameUi().autoAttack = false;
    m_chat.noticeSound = true;
    m_chat.slidesOn = false;
    m_world->GameUi().volume = 7;
    m_world->GameUi().glowDetail = 2;

    EXPECT_EQ(
        OptionsSettingsOf(*m_world, m_chat),
        (OptionsSettings{.autoAttack = false, .noticeSound = true, .slidesOn = false, .volume = 7, .glowDetail = 2}));
}

// 0x644730 in the game: the world's UI keeps auto attack, the volume and the glow.
TEST_F(WorldOptionsTest, AnOptionOfTheWorldIsWrittenToIt)
{
    ApplyOption(*m_world, m_chat, {.kind = Kind::GlowDetail, .value = 1});

    EXPECT_EQ(m_world->GameUi().glowDetail, 1);
}

// The chat keeps the notice sound and the banners.
TEST_F(WorldOptionsTest, AnOptionOfTheChatIsWrittenToIt)
{
    ApplyOption(*m_world, m_chat, {.kind = Kind::NoticeSound, .value = 1});

    EXPECT_TRUE(m_chat.noticeSound);
}

TEST_F(WorldOptionsTest, TheViewHasTheGameOptionsAndTheDragons)
{
    const OptionsView view = GameOptionsView(
        OptionsSettings{.autoAttack = false, .noticeSound = true, .slidesOn = false, .volume = 3, .glowDetail = 1},
        Ui::BarDragons::Hidden);

    EXPECT_EQ(view.itemGlow, 1);
    EXPECT_EQ(view.volume, 3);
    EXPECT_TRUE(view.noticeSound);
    EXPECT_FALSE(view.autoAttack);
    EXPECT_FALSE(view.helpBar);
    EXPECT_EQ(view.barDragons, static_cast<int>(Ui::BarDragons::Hidden));
}

// R29c: after writing the volume the original calls 0x632d80, the sound card's (P-C79).
TEST_F(WorldOptionsTest, TheGamesVolumeReachesTheSoundCard)
{
    RecordingSounds sounds;
    m_world->SoundRequests() = &sounds;
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    target.ApplyOption({.kind = Kind::Volume, .value = 6});

    EXPECT_EQ(m_world->GameUi().volume, 6);
    EXPECT_EQ(sounds.volumes, std::vector<std::uint8_t>{6});
}

TEST_F(WorldOptionsTest, AnotherOptionLeavesTheSoundCard)
{
    RecordingSounds sounds;
    m_world->SoundRequests() = &sounds;
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    target.ApplyOption({.kind = Kind::AutoAttack, .value = 0});

    EXPECT_FALSE(m_world->GameUi().autoAttack);
    EXPECT_TRUE(sounds.volumes.empty());
}

TEST_F(WorldOptionsTest, TheGamesDragonsAreTheWorlds)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    target.SetBarDragons(Ui::BarDragons::Shown);

    EXPECT_EQ(m_world->GameUi().barDragons, Ui::BarDragons::Shown);
}

TEST_F(WorldOptionsTest, TheGamesVideoGoesToTheClientsSettings)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    target.SetVSync(false);
    target.SetFpsLimit(144);
    target.SetSceneScale(60, 20);

    EXPECT_EQ(m_settings.calls,
              (std::vector<std::string>{"SetVSync(false)", "SetFpsLimit(144)", "SetSceneScale(60, 20)"}));
}

// Without the client's settings (a test's scene) the video changes reach nothing: a null settings is never followed.
TEST_F(WorldOptionsTest, WithoutSettingsTheGamesVideoGoesNowhere)
{
    WorldOptionsTarget target(*m_world, m_chat, nullptr);

    target.SetVSync(false);
    target.SetFpsLimit(144);
    target.SetSceneScale(60, 20);
}

// Each target, over the client's settings and without them.
void ExpectTheModernGraphicsGoToTheSettings(OptionsTarget& target, RecordingSettings& settings)
{
    EXPECT_TRUE(target.TakesModernGraphicsNow(true));
    EXPECT_TRUE(target.SetModernGraphics({.on = true}));
    settings.graphicsLive = false;
    EXPECT_FALSE(target.TakesModernGraphicsNow(true));
    EXPECT_FALSE(target.SetModernGraphics({.on = true}));
    EXPECT_EQ(settings.calls, (std::vector<std::string>{"SetModernGraphics(true)", "SetModernGraphics(true)"}));
}

TEST_F(WorldOptionsTest, TheGamesModernGraphicsGoToTheClientsSettings)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    ExpectTheModernGraphicsGoToTheSettings(target, m_settings);
}

TEST_F(WorldOptionsTest, WithoutSettingsTheGamesModernGraphicsWait)
{
    WorldOptionsTarget target(*m_world, m_chat, nullptr);

    EXPECT_FALSE(target.TakesModernGraphicsNow(true));
    EXPECT_FALSE(target.SetModernGraphics({.on = true}));
}

TEST_F(WorldOptionsTest, TheGamesLanguageGoesToTheClientsSettings)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    target.SetLanguage(1);

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetLanguage(1)"}));
}

TEST_F(WorldOptionsTest, WithoutSettingsTheGamesLanguageGoesNowhere)
{
    WorldOptionsTarget target(*m_world, m_chat, nullptr);

    target.SetLanguage(1);
}

TEST_F(WorldOptionsTest, TheGamesSoundsAndMusicGoToTheClientsSettings)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    static_cast<void>(target.SetSounds(false));
    static_cast<void>(target.SetMusic(true));

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetSounds(false)", "SetMusic(true)"}));
}

TEST_F(WorldOptionsTest, TheGamesSoundsAreWhatTheSettingsAnswer)
{
    m_settings.audioLive = false;
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_FALSE(target.SetSounds(true));
}

TEST_F(WorldOptionsTest, TheGamesMusicIsWhatTheSettingsAnswer)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_TRUE(target.SetMusic(true));
}

// Without the client's settings nothing turns them on or off now.
TEST_F(WorldOptionsTest, WithoutSettingsTheGamesSoundsAndMusicWaitForTheNextStart)
{
    WorldOptionsTarget target(*m_world, m_chat, nullptr);

    EXPECT_FALSE(target.SetSounds(false));
    EXPECT_FALSE(target.SetMusic(false));
}

// What the panel asks before Aceptar: what SetSounds and SetMusic would answer.
TEST_F(WorldOptionsTest, TheGamesSoundsTakeNowWhatTheSettingsTake)
{
    m_settings.soundsLive = false;
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_FALSE(target.TakesSoundsNow(true));
}

TEST_F(WorldOptionsTest, TheGamesSoundsTakeNowWhatTheSettingsTakeWhenTheyCan)
{
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_TRUE(target.TakesSoundsNow(true));
}

TEST_F(WorldOptionsTest, TheGamesSoundsTakeNowReadTheirOwnState)
{
    m_settings.musicLive = false;
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_TRUE(target.TakesSoundsNow(true));
}

TEST_F(WorldOptionsTest, TheGamesMusicTakesNowWhatTheSettingsTake)
{
    m_settings.musicLive = false;
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_FALSE(target.TakesMusicNow(true));
}

TEST_F(WorldOptionsTest, TheGamesMusicTakesNowWhatTheSettingsTakeWhenTheyCan)
{
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_TRUE(target.TakesMusicNow(true));
}

TEST_F(WorldOptionsTest, TheGamesMusicTakesNowReadTheirOwnState)
{
    m_settings.soundsLive = false;
    const WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_TRUE(target.TakesMusicNow(true));
}

TEST_F(WorldOptionsTest, WithoutSettingsTheGamesSoundsAndMusicTakeNothingNow)
{
    const WorldOptionsTarget target(*m_world, m_chat, nullptr);

    EXPECT_FALSE(target.TakesSoundsNow(false));
    EXPECT_FALSE(target.TakesMusicNow(false));
}

TEST_F(WorldOptionsTest, TheGamesScreenGoesToTheClientsSettings)
{
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    static_cast<void>(target.SetScreen({800, 600}, 1));
    target.SetInterfaceSize(125);

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetScreen(800 x 600, 1)", "SetInterfaceSize(125)"}));
}

TEST_F(WorldOptionsTest, TheGamesScreenIsWhatTheSettingsAnswer)
{
    m_settings.screenAnswer = ScreenAnswer::Unchanged;
    WorldOptionsTarget target(*m_world, m_chat, &m_settings);

    EXPECT_EQ(target.SetScreen({800, 600}, 1), ScreenAnswer::Unchanged);
}

// No window to change: the screen stays as it is.
TEST_F(WorldOptionsTest, WithoutSettingsTheGamesScreenIsRefused)
{
    WorldOptionsTarget target(*m_world, m_chat, nullptr);

    EXPECT_EQ(target.SetScreen({800, 600}, 1), ScreenAnswer::Refused);
}

// The selection keeps its options apart, without a world.
class LocalOptionsTest : public ::testing::Test
{
protected:
    OptionsSettings m_options;
    Ui::BarDragons m_dragons = Ui::BarDragons::Auto;
    RecordingSettings m_settings;
};

TEST_F(LocalOptionsTest, AnOptionIsWrittenToTheOnesKeptApart)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    target.ApplyOption({.kind = Kind::SlidesOn, .value = 0});

    EXPECT_FALSE(m_options.slidesOn);
}

TEST_F(LocalOptionsTest, TheDragonsAreTheOnesKeptApart)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    target.SetBarDragons(Ui::BarDragons::Hidden);

    EXPECT_EQ(m_dragons, Ui::BarDragons::Hidden);
}

TEST_F(LocalOptionsTest, TheVideoGoesToTheClientsSettings)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    target.SetVSync(true);
    target.SetFpsLimit(60);
    target.SetSceneScale(75, 40);

    EXPECT_EQ(m_settings.calls,
              (std::vector<std::string>{"SetVSync(true)", "SetFpsLimit(60)", "SetSceneScale(75, 40)"}));
}

// LocalOptionsTarget likewise.
TEST_F(LocalOptionsTest, WithoutSettingsTheVideoGoesNowhere)
{
    LocalOptionsTarget target(m_options, m_dragons, nullptr);

    target.SetVSync(true);
    target.SetFpsLimit(60);
    target.SetSceneScale(75, 40);
}

TEST_F(LocalOptionsTest, TheModernGraphicsGoToTheClientsSettings)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    ExpectTheModernGraphicsGoToTheSettings(target, m_settings);
}

TEST_F(LocalOptionsTest, WithoutSettingsTheModernGraphicsWait)
{
    LocalOptionsTarget target(m_options, m_dragons, nullptr);

    EXPECT_FALSE(target.TakesModernGraphicsNow(true));
    EXPECT_FALSE(target.SetModernGraphics({.on = true}));
}

TEST_F(LocalOptionsTest, TheLanguageGoesToTheClientsSettings)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    target.SetLanguage(1);

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetLanguage(1)"}));
}

TEST_F(LocalOptionsTest, WithoutSettingsTheLanguageGoesNowhere)
{
    LocalOptionsTarget target(m_options, m_dragons, nullptr);

    target.SetLanguage(1);
}

TEST_F(LocalOptionsTest, TheSoundsAndMusicGoToTheClientsSettings)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    static_cast<void>(target.SetSounds(true));
    static_cast<void>(target.SetMusic(false));

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetSounds(true)", "SetMusic(false)"}));
}

TEST_F(LocalOptionsTest, TheSoundsAreWhatTheSettingsAnswer)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_TRUE(target.SetSounds(false));
}

TEST_F(LocalOptionsTest, TheMusicIsWhatTheSettingsAnswer)
{
    m_settings.audioLive = false;
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_FALSE(target.SetMusic(true));
}

TEST_F(LocalOptionsTest, WithoutSettingsTheSoundsAndMusicWaitForTheNextStart)
{
    LocalOptionsTarget target(m_options, m_dragons, nullptr);

    EXPECT_FALSE(target.SetSounds(false));
    EXPECT_FALSE(target.SetMusic(false));
}

TEST_F(LocalOptionsTest, TheSoundsTakeNowWhatTheSettingsTake)
{
    m_settings.soundsLive = false;
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_FALSE(target.TakesSoundsNow(true));
}

TEST_F(LocalOptionsTest, TheSoundsTakeNowWhatTheSettingsTakeWhenTheyCan)
{
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_TRUE(target.TakesSoundsNow(true));
}

TEST_F(LocalOptionsTest, TheSoundsTakeNowReadTheirOwnState)
{
    m_settings.musicLive = false;
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_TRUE(target.TakesSoundsNow(true));
}

TEST_F(LocalOptionsTest, TheMusicTakesNowWhatTheSettingsTake)
{
    m_settings.musicLive = false;
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_FALSE(target.TakesMusicNow(true));
}

TEST_F(LocalOptionsTest, TheMusicTakesNowWhatTheSettingsTakeWhenTheyCan)
{
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_TRUE(target.TakesMusicNow(true));
}

TEST_F(LocalOptionsTest, TheMusicTakesNowReadTheirOwnState)
{
    m_settings.soundsLive = false;
    const LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_TRUE(target.TakesMusicNow(true));
}

TEST_F(LocalOptionsTest, WithoutSettingsTheSoundsAndMusicTakeNothingNow)
{
    const LocalOptionsTarget target(m_options, m_dragons, nullptr);

    EXPECT_FALSE(target.TakesSoundsNow(false));
    EXPECT_FALSE(target.TakesMusicNow(false));
}

TEST_F(LocalOptionsTest, TheScreenGoesToTheClientsSettings)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    static_cast<void>(target.SetScreen({1024, 768}, 2));
    target.SetInterfaceSize(90);

    EXPECT_EQ(m_settings.calls, (std::vector<std::string>{"SetScreen(1024 x 768, 2)", "SetInterfaceSize(90)"}));
}

TEST_F(LocalOptionsTest, TheScreenIsWhatTheSettingsAnswer)
{
    LocalOptionsTarget target(m_options, m_dragons, &m_settings);

    EXPECT_EQ(target.SetScreen({1024, 768}, 2), ScreenAnswer::Changed);
}

TEST_F(LocalOptionsTest, WithoutSettingsTheScreenIsRefused)
{
    LocalOptionsTarget target(m_options, m_dragons, nullptr);

    EXPECT_EQ(target.SetScreen({1024, 768}, 2), ScreenAnswer::Refused);
}
} // namespace
} // namespace Client::GameGui
