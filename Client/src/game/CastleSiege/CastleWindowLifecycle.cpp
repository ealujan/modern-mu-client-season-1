#include "CastleSiege/CastleSiegeReceive.h"
#include "Protocol/Outgoing.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "Core/IClock.h"
#include "Kernel/FaithfulPacer.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldEntryResources.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Chat/GameMessages.h"
#include "Ui/GamePanels.h"
#include "Ui/GameUiContext.h"
#include "Items/InventoryMoves.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/GameText.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Models/Cloth.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
constexpr std::uint8_t GuildMaster = 0x80;
constexpr Audio::SoundId WindowCloseSound = Sound::CreateWindowSound;
constexpr std::size_t BusySeniorText = (0x77354e8 - 0x76bd1dc) / 300;

Core::Expected<void, std::string> Warn(Kernel::WorldRuntime& runtime, CastleWindowServices services, std::size_t id)
{
    const auto text = Ui::TextAt(services.texts, id);
    if (!text || services.measure == nullptr)
        return Core::Unexpected(std::string("0x555190: el aviso del castillo sin Text.bmd o medidor"));
    return Chat::AddGameMessage(runtime, *services.measure, services.screen, {}, *text, 2);
}

Core::Expected<void, std::string> CancelOwnedDialog(Kernel::WorldState& world, const CastleSender& send,
                                                    PanelDialogAnswerer answer, std::uint32_t& owned)
{
    if (Ui::PanelDialogHandle(world.Runtime().panels.delegated.panelDialog) != owned)
        return {};
    auto cancelled = CastleUi::CancelPopup(world, send, answer);
    if (!cancelled.HasValue())
        return cancelled;
    owned = 0;
    return {};
}

Core::Expected<bool, std::string> CloseSenior(Ui::PanelContext& panels, Kernel::WorldState& world,
                                              const CastleSender& send, PanelDialogAnswerer answer,
                                              CastleWindowServices services)
{
    auto& runtime = world.Runtime();
    auto& delegated = runtime.panels.delegated;
    if (delegated.castleSiegeList == 0)
        return true;
    if (CastleSeniorBusy(world))
    {
        if (auto warning = Warn(runtime, services, BusySeniorText); !warning.HasValue())
            return Core::Unexpected(std::move(warning).Error());
        return false;
    }
    if (!send)
        return Core::Unexpected(std::string("0x661bc0: cerrar Senior sin el cable"));
    // 0x661bc0: turn Senior off before closing its helper; the tab's mode is not reset.
    delegated.castleSiegeList = 0;
    Ui::PanelRegistry registry(runtime.panels, panels);
    if (registry.IsOpen(Ui::InventoryPanel))
    {
        if (auto inventory = registry.Close(Ui::InventoryPanel); !inventory.HasValue())
            return Core::Unexpected(std::move(inventory).Error());
    }
    auto& window = runtime.castleSiege.senior;
    send(window.closeWith87 ? Protocol::Npc::WriteChaosBoxClose() : Protocol::Session::WriteWindowClose());
    runtime.RequestSound(WindowCloseSound);
    if (auto cancelled = CancelOwnedDialog(world, send, answer, window.dialogId); !cancelled.HasValue())
        return Core::Unexpected(std::move(cancelled).Error());
    return true;
}

Core::Expected<bool, std::string> CloseHunt(Kernel::WorldState& world, const CastleSender& send,
                                            PanelDialogAnswerer answer)
{
    auto& runtime = world.Runtime();
    if (runtime.panels.delegated.secondCastleSiege == 0)
        return true;
    if (!send)
        return Core::Unexpected(std::string("0x6487d0: cerrar HuntZone sin el cable"));
    send(Protocol::Session::WriteWindowClose());
    runtime.panels.delegated.secondCastleSiege = 0;
    if (auto cancelled = CancelOwnedDialog(world, send, answer, runtime.castleSiege.huntZone.dialogId);
        !cancelled.HasValue())
        return Core::Unexpected(std::move(cancelled).Error());
    return true;
}
} // namespace

bool CastleSeniorBusy(const Kernel::WorldState& world)
{
    // 0x661b90: exactly the 32 slots of 0x7d2d380..0x7d2dc80, by the type WORD, not by occupied.
    return world.Runtime().cursorItemCount > 0 ||
           std::ranges::any_of(world.Runtime().npcGrids.chaosBox, [](const auto& item) { return item.id != 0xffff; });
}

bool HeroCanCraftAtTheCastle(const Kernel::WorldState& world)
{
    const auto& hero = world.Hero();
    return static_cast<std::int16_t>(hero.word1f2) >= 0 && hero.guildStatus == GuildMaster;
}

void LendTheCastleLifecycleTo(Ui::PanelContext& panels, Kernel::WorldState& world, Crt::CrtRandom& /*random*/,
                              const CastleSender& send, PanelDialogAnswerer answer, CastleWindowServices services)
{
    panels.castleWindowOpened = [&world, send](Ui::PanelId id) -> Core::Expected<void, std::string>
    {
        auto& delegated = world.Runtime().panels.delegated;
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
    };
    panels.castleWindowClosing = [&panels, &world, send, answer, services](Ui::PanelId id)
    {
        return id == Ui::SecondCastleSiegePanel ? CloseHunt(world, send, answer)
                                                : CloseSenior(panels, world, send, answer, services);
    };
    panels.castleSeniorBlocked = [&world, services]() { return Warn(world.Runtime(), services, BusySeniorText); };
}

void LendTheCastlePanelServices(Ui::GamePanels& panels, Kernel::WorldState& world, Crt::CrtRandom& random,
                                const CastleSender& send, const Kernel::WorldEntryResources* entryResources,
                                CastleWindowServices services)
{
    panels.LendTheSession(world, random, send, {});
    if (send)
        panels.LendTheWindowClose([send]() { send(Protocol::Session::WriteWindowClose()); });
    panels.LendTheCastleRequests(world, send, services);
    if (entryResources == nullptr)
        return;
    std::function<Core::Expected<void, std::string>(Protocol::Outgoing)> sender =
        [send](Protocol::Outgoing packet) -> Core::Expected<void, std::string>
    {
        if (!send)
            return Core::Unexpected(std::string("la ventana del NPC se cierra sin el cable"));
        send(std::move(packet));
        return {};
    };
    panels.LendTheNpcWindows(world, random, Items::InventoryServicesOf(*entryResources), std::move(sender));
}

void LendTheCastlePanelServices(Ui::GamePanels& panels, const CastleReceiveContext& context)
{
    LendTheCastlePanelServices(
        panels, context.world, context.random, context.send, context.entryResources,
        {.measure = context.measure, .texts = context.texts, .screen = context.screen, .now = context.tick});
}

void LendTheCastlePanelServices(Ui::GamePanels& panels, const Kernel::WorldEntryResources& resources,
                                const CastleSender& send)
{
    LendTheCastlePanelServices(panels, resources.world, resources.cloth.random, send ? send : resources.sendGamePacket,
                               &resources,
                               {.measure = resources.textMeasure,
                                .texts = resources.texts,
                                .screen = resources.screen ? resources.screen() : Core::PixelSize{640, 480},
                                .now = resources.clock != nullptr ? Kernel::TickCountMs(resources.clock->Now()) : 0u});
    // The session can lend these two channels separately; the NPC one keeps its Expected if send fails.
    if (resources.sendNpcWindowPacket)
        panels.LendTheNpcWindows(resources.world, resources.cloth.random, Items::InventoryServicesOf(resources),
                                 resources.sendNpcWindowPacket);
    if (resources.sendWindowClose)
        panels.LendTheWindowClose(resources.sendWindowClose);
}

void LendTheCastleWindowStepsTo(Ui::PanelContext& panels, const Ui::GameUiContext& context, PanelDialogAnswerer answer)
{
    if (context.requests != nullptr)
    {
        const CastleSender send = [requests = context.requests](Protocol::Outgoing packet)
        { requests->SendGamePacket(std::move(packet)); };
        LendTheCastleLifecycleTo(
            panels, context.world, context.random, send, answer,
            {.measure = context.measure, .texts = context.texts, .screen = context.screen, .now = context.systemTime});
    }
    panels.castleWindowStep = [context, answer](Ui::PanelId id) { return StepTheCastleWindow(context, id, answer); };
}
} // namespace Client::CastleSiege
