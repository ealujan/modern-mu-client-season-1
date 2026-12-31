#pragma once

#include "GameApi.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

// Where the scenes keep the game options the panel changes: in the world's UI and the chat, auto attack (0x6c8e3c,
// ui.autoAttack), the notice sound (0x77f3b78, chat.noticeSound), the banners (0x6c7a8c, chat.slidesOn), the volume
// (0x7d3a118, ui.volume), the glow (0x6c9dcc, ui.glowDetail) and the bar's dragons (ui.barDragons).
namespace Client::GameGui
{
class IClientSettings;

// 0x6446e0: what the old windows read when built.
[[nodiscard]] GAME_API OptionsSettings OptionsSettingsOf(const Kernel::WorldState& world,
                                                         const Chat::ChatRuntime& chat);

// 0x644730: `event`'s global. With the volume, the original then calls 0x632d80 (0x41eed0's DirectSound), from CL10
// (P-C79): WorldOptionsTarget does.
GAME_API void ApplyOption(Kernel::WorldState& world, Chat::ChatRuntime& chat, const OptionsEvent& event);

// The panel's view with the game's options; the client's own are IClientSettings's.
[[nodiscard]] GAME_API OptionsView GameOptionsView(const OptionsSettings& settings, Ui::BarDragons dragons);

// The changes over the world and its chat, the volume to the sound card too; the screen, the interface size, the
// language, VSync, the FPS cap, the scene's scale, the experimental graphics, the sounds and the music to the client's
// settings, if there are any (without them the screen is refused, and the last three turned on wait for the next
// start). All of them outlive it.
class GAME_API WorldOptionsTarget final : public OptionsTarget
{
public:
    WorldOptionsTarget(Kernel::WorldState& world, Chat::ChatRuntime& chat, IClientSettings* settings);

    void ApplyOption(const OptionsEvent& event) override;
    void SetBarDragons(Ui::BarDragons dragons) override;
    void SetVSync(bool on) override;
    void SetFpsLimit(int fps) override;
    void SetSceneScale(int renderScale, int sharpness) override;
    [[nodiscard]] bool SetModernGraphics(const ModernGraphics& graphics) override;
    [[nodiscard]] bool SetSounds(bool on) override;
    [[nodiscard]] bool SetMusic(bool on) override;
    [[nodiscard]] bool TakesModernGraphicsNow(bool on) const override;
    [[nodiscard]] bool TakesSoundsNow(bool on) const override;
    [[nodiscard]] bool TakesMusicNow(bool on) const override;
    [[nodiscard]] ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override;
    void SetInterfaceSize(int percent) override;
    void SetLanguage(int language) override;

private:
    Kernel::WorldState& m_world;
    Chat::ChatRuntime& m_chat;
    IClientSettings* m_settings;
};

// Over options kept apart, as the selection keeps them without a world.
class GAME_API LocalOptionsTarget final : public OptionsTarget
{
public:
    LocalOptionsTarget(OptionsSettings& options, Ui::BarDragons& dragons, IClientSettings* settings);

    void ApplyOption(const OptionsEvent& event) override;
    void SetBarDragons(Ui::BarDragons dragons) override;
    void SetVSync(bool on) override;
    void SetFpsLimit(int fps) override;
    void SetSceneScale(int renderScale, int sharpness) override;
    [[nodiscard]] bool SetModernGraphics(const ModernGraphics& graphics) override;
    [[nodiscard]] bool SetSounds(bool on) override;
    [[nodiscard]] bool SetMusic(bool on) override;
    [[nodiscard]] bool TakesModernGraphicsNow(bool on) const override;
    [[nodiscard]] bool TakesSoundsNow(bool on) const override;
    [[nodiscard]] bool TakesMusicNow(bool on) const override;
    [[nodiscard]] ScreenAnswer SetScreen(Platform::Resolution size, int displayMode) override;
    void SetInterfaceSize(int percent) override;
    void SetLanguage(int language) override;

private:
    OptionsSettings& m_options;
    Ui::BarDragons& m_dragons;
    IClientSettings* m_settings;
};
} // namespace Client::GameGui
