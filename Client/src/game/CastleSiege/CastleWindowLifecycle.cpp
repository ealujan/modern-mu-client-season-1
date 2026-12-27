#include "CastleSiege/In/CastleSiegeReceive.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Chat/GameMessages.h"
#include "Ui/GameUiState.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/GameUiContext.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegeView.h"
#include "CastleSiege/CastleWindowView.h"
#include "Ui/GameText.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Render/ReferenceScreen.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <string>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
constexpr Audio::SoundId WindowCloseSound = Sound::CreateWindowSound;
constexpr std::size_t BusySeniorText = (0x77354e8 - 0x76bd1dc) / 300;

// What Senior's busy notice (0x555190) measures and reads.
struct CastleWindowServices
{
    const Render::Text::ITextMeasure* measure = nullptr;
    const Tables::TextTable* texts = nullptr;
    Core::PixelSize screen = Render::ReferenceScreen;
};

CastleWindowServices ServicesOf(const Render::Text::ITextMeasure* measure, const Tables::TextTable* texts,
                                const std::function<Core::PixelSize()>& screen)
{
    return {.measure = measure, .texts = texts, .screen = screen ? screen() : Render::ReferenceScreen};
}

Core::Expected<void, std::string> Warn(Kernel::WorldState& world, Chat::ChatRuntime& chat,
                                       CastleWindowServices services, std::size_t id)
{
    const auto text = Ui::TextAt(services.texts, id);
    if (!text || services.measure == nullptr)
        return Core::Unexpected(std::string("0x555190: el aviso del castillo sin Text.bmd o medidor"));
    return Chat::AddGameMessage(world, chat, *services.measure, services.screen, {}, *text, 2);
}

Core::Expected<void, std::string> CancelOwnedDialog(Kernel::WorldState& world, const CastleSender& send,
                                                    PanelDialogAnswerer answer, std::uint32_t& owned)
{
    if (Ui::PanelDialogHandle(world.Panels().delegated.panelDialog) != owned)
        return {};
    auto cancelled = CastleUi::CancelPopup(world, send, answer);
    if (!cancelled.HasValue())
        return cancelled;
    owned = 0;
    return {};
}

Core::Expected<bool, std::string> CloseSenior(Kernel::WorldState& world, const CastleStates& states,
                                              Crt::CrtRandom& random, const CastleSender& send,
                                              PanelDialogAnswerer answer, CastleWindowServices services)
{
    auto& delegated = world.Panels().delegated;
    if (delegated.castleSiegeList == 0)
        return true;
    if (Ui::CastleSeniorBusy(world))
    {
        if (auto warning = Warn(world, states.chat, services, BusySeniorText); !warning.HasValue())
            return Core::Unexpected(std::move(warning).Error());
        return false;
    }
    if (!send)
        return Core::Unexpected(std::string("0x661bc0: cerrar Senior sin el cable"));
    // 0x661bc0: turn Senior off before closing its helper; the tab's mode is not reset.
    delegated.castleSiegeList = 0;
    Ui::PanelRegistry registry(world, random);
    if (registry.IsOpen(Ui::InventoryPanel))
    {
        if (auto inventory = registry.Close(Ui::InventoryPanel); !inventory.HasValue())
            return Core::Unexpected(std::move(inventory).Error());
    }
    auto& window = states.castle.senior;
    send(window.closeWith87 ? Protocol::Npc::WriteChaosBoxClose() : Protocol::Session::WriteWindowClose());
    world.RequestSound(WindowCloseSound);
    if (auto cancelled = CancelOwnedDialog(world, send, answer, window.dialogId); !cancelled.HasValue())
        return Core::Unexpected(std::move(cancelled).Error());
    return true;
}

Core::Expected<bool, std::string> CloseHunt(Kernel::WorldState& world, CastleSiegeState& castle,
                                            const CastleSender& send, PanelDialogAnswerer answer)
{
    if (world.Panels().delegated.secondCastleSiege == 0)
        return true;
    if (!send)
        return Core::Unexpected(std::string("0x6487d0: cerrar HuntZone sin el cable"));
    send(Protocol::Session::WriteWindowClose());
    world.Panels().delegated.secondCastleSiege = 0;
    if (auto cancelled = CancelOwnedDialog(world, send, answer, castle.huntZone.dialogId); !cancelled.HasValue())
        return Core::Unexpected(std::move(cancelled).Error());
    return true;
}

Core::Expected<void, std::string> OpenTheCastleWindow(Kernel::WorldState& world, const CastleSender& send,
                                                      Ui::PanelId id)
{
    auto& delegated = world.Panels().delegated;
    if (id == Ui::SecondCastleSiegePanel)
    {
        delegated.secondCastleSiege = 1; // 0x6487c0: without a query or a reset of the mode.
        return {};
    }
    if (delegated.castleSiegeList != 0)
        return {};
    if (!send)
        return Core::Unexpected(std::string("0x661310: abrir Senior sin el cable"));
    // 0x661310: these two fields are written BEFORE the three sends.
    delegated.castleSiegeList = 1;
    delegated.castleSiegeListMode = 0;
    send(Protocol::CastleSiege::WriteNpcListRequest(1));
    send(Protocol::CastleSiege::WriteNpcListRequest(2));
    send(Protocol::CastleSiege::WriteTaxInfoRequest());
    return {};
}

// 0x64ae10..0x64b0d9: first the C1 04 B2 03; byte +4 stays at 1 after the send.
void OpenTheRegistration(Kernel::WorldState& world, const CastleSender& send)
{
    auto& opened = world.Panels().delegated.castleSiege;
    if (opened != 0)
        return;
    send(Protocol::CastleSiege::WriteRegistrationRequest());
    opened = 1;
}

// 0x64b200..0x64b3db: the state changes after the send is attempted.
void CloseTheRegistration(Kernel::WorldState& world, CastleSiegeState& castle, const CastleSender& send)
{
    auto& opened = world.Panels().delegated.castleSiege;
    if (opened == 0)
        return;
    send(Protocol::Session::WriteWindowClose());
    opened = 0;
    castle.registration.tab = 0;
}

void OpenTheSiegeControl(Kernel::WorldState& world, CastleSiegeState& castle, Ui::PanelId id, std::uint32_t auxiliary)
{
    if (id == Ui::SiegeGatePanel)
    {
        OpenTheSiegeGate(world, castle, static_cast<std::uint16_t>(auxiliary));
        return;
    }
    castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Weapon)).Opened();
    world.Panels().delegated.siegeWeapon = id == Ui::SiegeWeaponPanel ? 1 : 2;
    castle.siegeBattleUi.weaponChoice = 0;
}

void CloseTheSiegeControl(Kernel::WorldState& world, CastleSiegeState& castle, const CastleSender& send, Ui::PanelId id)
{
    if (id == Ui::SiegeGatePanel)
    {
        // 0x44f120: first it clears the fields, then the 31 goes out.
        world.Panels().delegated.siegeGate = 0;
        castle.siegeBattleUi.gateKey = 0;
        send(Protocol::Session::WriteWindowClose());
        return;
    }
    // 0x657ba7..0x657daf and 0x657dc1..0x657f8e: the registry sends the 31 before 0x44dcf0.
    send(Protocol::Session::WriteWindowClose());
    world.Panels().delegated.siegeWeapon = 0;
    castle.siegeBattleUi.weaponChoice = 0;
}

// The next opening takes the original's places until the window is drawn again.
void ForgetTheZones(CastleSiegeState& castle, CastleLayer layer)
{
    castle.windowZones.at(static_cast<std::size_t>(layer)).Opened();
}

std::string WithoutTheWire(Ui::PanelId id)
{
    return std::format("0x657ab0({:#x}): el castillo sin el cable", id);
}
} // namespace

CastlePanels::CastlePanels(Kernel::WorldState& world, CastleStates states, Crt::CrtRandom& random, CastleSender send,
                           PanelDialogAnswerer answer, const Render::Text::ITextMeasure* measure,
                           const Tables::TextTable* texts, std::function<Core::PixelSize()> screen)
    : m_world(world), m_states(states), m_random(random), m_send(std::move(send)), m_answer(answer), m_measure(measure),
      m_texts(texts), m_screen(std::move(screen))
{
}

Core::Expected<void, std::string> CastlePanels::Opened(Ui::PanelId id, std::uint32_t auxiliary,
                                                       const Ui::GameUiContext* /*frame*/)
{
    switch (id)
    {
    case Ui::CastleSiegePanel:
        if (!m_send)
            return Core::Unexpected(std::format("0x6599a0({:#x}): abrir el registro del castillo sin el cable", id));
        OpenTheRegistration(m_world, m_send);
        return {};
    case Ui::SiegeWeaponPanel:
    case Ui::SecondSiegeWeaponPanel:
    case Ui::SiegeGatePanel:
        OpenTheSiegeControl(m_world, m_states.castle, id, auxiliary);
        return {};
    default:
        return OpenTheCastleWindow(m_world, m_send, id);
    }
}

Core::Expected<bool, std::string> CastlePanels::Closing(Ui::PanelId id, bool /*aux*/)
{
    switch (id)
    {
    case Ui::CastleSiegePanel:
        if (!m_send)
            return Core::Unexpected(WithoutTheWire(id));
        CloseTheRegistration(m_world, m_states.castle, m_send);
        ForgetTheZones(m_states.castle, CastleLayer::Registration);
        return true;
    case Ui::SiegeWeaponPanel:
    case Ui::SecondSiegeWeaponPanel:
    case Ui::SiegeGatePanel:
        if (!m_send)
            return Core::Unexpected(WithoutTheWire(id));
        CloseTheSiegeControl(m_world, m_states.castle, m_send, id);
        return true;
    case Ui::SecondCastleSiegePanel:
        ForgetTheZones(m_states.castle, CastleLayer::Hunt);
        return CloseHunt(m_world, m_states.castle, m_send, m_answer);
    default:
        break;
    }
    auto closed = CloseSenior(m_world, m_states, m_random, m_send, m_answer, ServicesOf(m_measure, m_texts, m_screen));
    if (closed.HasValue() && closed.Value())
    {
        // Opened again, the window has the original's places until its document lays it out.
        ForgetTheZones(m_states.castle, CastleLayer::Senior);
        m_world.GameUi().npcLayouts.castleCraft = {};
    }
    return closed;
}

Core::Expected<void, std::string> CastlePanels::Refused(Ui::PanelId /*id*/)
{
    return Warn(m_world, m_states.chat, ServicesOf(m_measure, m_texts, m_screen), BusySeniorText);
}

Core::Expected<void, std::string> CastlePanels::Step(Ui::PanelId id, const Ui::GameUiContext& frame)
{
    return StepTheCastleWindow(frame, m_states, id, m_answer);
}

Core::Expected<void, std::string> CastlePanels::Draw(Ui::PanelId window, Ui::GameHudContext& context,
                                                     Ui::PanelRegistry& panels)
{
    switch (window)
    {
    case Ui::SiegeWeaponPanel:
        return DrawTheSiegeControls(context, m_states.castle);
    case Ui::CastleSiegePanel:
        return DrawTheCastleWindows(context, m_states.castle);
    default:
        return IPanel::Draw(window, context, panels);
    }
}
} // namespace Client::CastleSiege
