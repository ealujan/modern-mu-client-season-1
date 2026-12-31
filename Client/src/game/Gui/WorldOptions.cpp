#include "Gui/WorldOptions.h"

#include "Chat/ChatRuntime.h"
#include "Gui/ClientSettings.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Kernel/WorldState.h"
#include "Platform/Resolution.h"
#include "Ui/BarDragons.h"
#include "Ui/GameUiState.h"

#include <cstdint>

namespace Client::GameGui
{
OptionsSettings OptionsSettingsOf(const Kernel::WorldState& world, const Chat::ChatRuntime& chat)
{
    return OptionsSettings{.autoAttack = world.GameUi().autoAttack,
                           .noticeSound = chat.noticeSound,
                           .slidesOn = chat.slidesOn,
                           .volume = world.GameUi().volume,
                           .glowDetail = world.GameUi().glowDetail};
}

void ApplyOption(Kernel::WorldState& world, Chat::ChatRuntime& chat, const OptionsEvent& event)
{
    OptionsSettings settings = OptionsSettingsOf(world, chat);
    ApplyOption(settings, event);
    Ui::GameUiState& ui = world.GameUi();
    ui.autoAttack = settings.autoAttack;
    chat.noticeSound = settings.noticeSound;
    chat.slidesOn = settings.slidesOn;
    ui.volume = settings.volume;
    ui.glowDetail = settings.glowDetail;
}

OptionsView GameOptionsView(const OptionsSettings& settings, Ui::BarDragons dragons)
{
    OptionsView view;
    view.itemGlow = settings.glowDetail;
    view.volume = settings.volume;
    view.noticeSound = settings.noticeSound;
    view.autoAttack = settings.autoAttack;
    view.helpBar = settings.slidesOn;
    view.barDragons = static_cast<int>(dragons);
    return view;
}

WorldOptionsTarget::WorldOptionsTarget(Kernel::WorldState& world, Chat::ChatRuntime& chat, IClientSettings* settings)
    : m_world(world), m_chat(chat), m_settings(settings)
{
}

void WorldOptionsTarget::ApplyOption(const OptionsEvent& event)
{
    GameGui::ApplyOption(m_world, m_chat, event);
    if (event.kind == OptionsEvent::Kind::Volume)
        m_world.SetSoundVolume(static_cast<std::uint8_t>(event.value));
}

void WorldOptionsTarget::SetBarDragons(Ui::BarDragons dragons)
{
    m_world.GameUi().barDragons = dragons;
}

void WorldOptionsTarget::SetVSync(bool on)
{
    if (m_settings != nullptr)
        m_settings->SetVSync(on);
}

void WorldOptionsTarget::SetFpsLimit(int fps)
{
    if (m_settings != nullptr)
        m_settings->SetFpsLimit(fps);
}

void WorldOptionsTarget::SetSceneScale(int renderScale, int sharpness)
{
    if (m_settings != nullptr)
        m_settings->SetSceneScale(renderScale, sharpness);
}

bool WorldOptionsTarget::SetModernGraphics(const ModernGraphics& graphics)
{
    return m_settings != nullptr && m_settings->SetModernGraphics(graphics);
}

bool WorldOptionsTarget::SetSounds(bool on)
{
    return m_settings != nullptr && m_settings->SetSounds(on);
}

bool WorldOptionsTarget::SetMusic(bool on)
{
    return m_settings != nullptr && m_settings->SetMusic(on);
}

bool WorldOptionsTarget::TakesModernGraphicsNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesModernGraphicsNow(on);
}

bool WorldOptionsTarget::TakesSoundsNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesSoundsNow(on);
}

bool WorldOptionsTarget::TakesMusicNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesMusicNow(on);
}

ScreenAnswer WorldOptionsTarget::SetScreen(Platform::Resolution size, int displayMode)
{
    return m_settings != nullptr ? m_settings->SetScreen(size, displayMode) : ScreenAnswer::Refused;
}

void WorldOptionsTarget::SetInterfaceSize(int percent)
{
    if (m_settings != nullptr)
        m_settings->SetInterfaceSize(percent);
}

void WorldOptionsTarget::SetLanguage(int language)
{
    if (m_settings != nullptr)
        m_settings->SetLanguage(language);
}

LocalOptionsTarget::LocalOptionsTarget(OptionsSettings& options, Ui::BarDragons& dragons, IClientSettings* settings)
    : m_options(options), m_dragons(dragons), m_settings(settings)
{
}

void LocalOptionsTarget::ApplyOption(const OptionsEvent& event)
{
    GameGui::ApplyOption(m_options, event);
}

void LocalOptionsTarget::SetBarDragons(Ui::BarDragons dragons)
{
    m_dragons = dragons;
}

void LocalOptionsTarget::SetVSync(bool on)
{
    if (m_settings != nullptr)
        m_settings->SetVSync(on);
}

void LocalOptionsTarget::SetFpsLimit(int fps)
{
    if (m_settings != nullptr)
        m_settings->SetFpsLimit(fps);
}

void LocalOptionsTarget::SetSceneScale(int renderScale, int sharpness)
{
    if (m_settings != nullptr)
        m_settings->SetSceneScale(renderScale, sharpness);
}

bool LocalOptionsTarget::SetModernGraphics(const ModernGraphics& graphics)
{
    return m_settings != nullptr && m_settings->SetModernGraphics(graphics);
}

bool LocalOptionsTarget::SetSounds(bool on)
{
    return m_settings != nullptr && m_settings->SetSounds(on);
}

bool LocalOptionsTarget::SetMusic(bool on)
{
    return m_settings != nullptr && m_settings->SetMusic(on);
}

bool LocalOptionsTarget::TakesModernGraphicsNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesModernGraphicsNow(on);
}

bool LocalOptionsTarget::TakesSoundsNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesSoundsNow(on);
}

bool LocalOptionsTarget::TakesMusicNow(bool on) const
{
    return m_settings != nullptr && m_settings->TakesMusicNow(on);
}

ScreenAnswer LocalOptionsTarget::SetScreen(Platform::Resolution size, int displayMode)
{
    return m_settings != nullptr ? m_settings->SetScreen(size, displayMode) : ScreenAnswer::Refused;
}

void LocalOptionsTarget::SetInterfaceSize(int percent)
{
    if (m_settings != nullptr)
        m_settings->SetInterfaceSize(percent);
}

void LocalOptionsTarget::SetLanguage(int language)
{
    if (m_settings != nullptr)
        m_settings->SetLanguage(language);
}
} // namespace Client::GameGui
