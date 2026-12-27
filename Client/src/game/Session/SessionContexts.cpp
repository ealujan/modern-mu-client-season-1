#include "Session/SessionContexts.h"

#include "CastleSiege/CastleSiegeState.h"
#include "Core/Expected.h"
#include "Events/EventsState.h"
#include "Hud/ModuleStates.h"
#include "Kernel/TickCount.h"
#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Outgoing.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Chat/In/ChatReceive.h"
#include "Events/In/EventPackets.h"
#include "FrontEnd/Out/SessionRequests.h"
#include "Guild/GuildPanels.h"
#include "Guild/In/GuildReceive.h"
#include "Movement/Out/MovementRequests.h"
#include "Npc/Out/NpcRequests.h"
#include "Session/ServerSession.h"
#include "Kernel/WorldEntryResources.h"
#include "Tables/PlayerModels.h"
#include "Render/ReferenceScreen.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Session
{
namespace
{
// Without a window to measure, the original's 640x480.
constexpr Core::PixelSize ScreenWithoutAWindow = Render::ReferenceScreen;
} // namespace

Kernel::WorldEntryResources WithTheSession(const Kernel::WorldEntryResources& resources,
                                           Session::ServerSession& session)
{
    Kernel::WorldEntryResources bound = resources;
    bound.requestCastleSiegeState = [&session] { Movement::Out::RequestCastleSiegeState(session.WorldSender()); };
    bound.requestCrywolfState = [&session] { Movement::Out::RequestCrywolfState(session.WorldSender()); };
    bound.sendNpcWindowPacket = [&session](Protocol::Outgoing packet)
    { return session.WorldSender().Send(std::move(packet)); };
    bound.sendWindowClose = [&session] { Npc::Out::SendWindowClose(session.WorldSender()); };
    bound.sendGamePacket = [&session](Protocol::Outgoing outgoing)
    { static_cast<void>(session.WorldSender().Send(std::move(outgoing))); };
    return bound;
}

Chat::ChatReceiveContext ChatContextOf(const Kernel::WorldEntryResources& resources, Session::ServerSession& session)
{
    const Protocol::FrontEnd::CharacterEntry* chosen = session.ChosenCharacter();
    Kernel::WorldState& world = resources.world;
    return Chat::ChatReceiveContext{
        .world = world,
        .chat = world.States().chat,
        .random = resources.cloth.random,
        .measure = resources.textMeasure,
        .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
        .scene = resources.scene ? resources.scene() : std::nullopt,
        .texts = resources.texts,
        .chosenSlot = chosen != nullptr ? std::optional<std::uint8_t>(chosen->slot) : std::nullopt,
        .talkToTheGuildMaster = &Guild::In::TalkToTheGuildMaster,
        .addTheGuildNotice =
            [&world](const Render::Text::ITextMeasure& measure, Core::PixelSize screen, std::string_view text)
        { return Guild::In::AddTheNoticeToTheGuildWindow(world, world.States().guild, measure, screen, text); },
        .requestServerList = [&session]
        { FrontEnd::Out::ResendServerListRequest(session.WorldSender(), session.Log()); },
        .rooms = &session,
        .worldEntry = &resources};
}

Guild::In::GuildReceiveContext GuildContextOf(const Kernel::WorldEntryResources& resources,
                                              Session::ServerSession& session)
{
    const std::uint32_t now =
        resources.clock != nullptr
            ? static_cast<std::uint32_t>(
                  std::chrono::duration_cast<std::chrono::milliseconds>(resources.clock->Now()).count())
            : 0U;
    Session::RuntimeStates& runtime = resources.world.States();
    return Guild::In::GuildReceiveContext{.world = resources.world,
                                          .guild = runtime.guild,
                                          .chat = runtime.chat,
                                          .battleScores = runtime.events.battleScores,
                                          .random = resources.cloth.random,
                                          .measure = resources.textMeasure,
                                          .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
                                          .texts = resources.texts,
                                          .playerKey = session.PlayerIndex(),
                                          .now = now,
                                          .send = [&session](Protocol::Outgoing packet)
                                          { static_cast<void>(session.WorldSender().Send(std::move(packet))); },
                                          .models = &resources.models,
                                          .worldEntry = &resources};
}

Core::Expected<bool, std::string> AnswerThePanelDialog(Kernel::WorldState& world, const Guild::GuildSender& send,
                                                       Ui::PanelDialogOwner owner, std::uint32_t reason)
{
    return Guild::AnswerThePanelDialog(world, world.States().guild, world.States().castleSiege.data, send, owner,
                                       reason);
}

Hud::ModuleStates HudModuleStatesOf(Kernel::WorldState& world)
{
    Session::RuntimeStates& runtime = world.States();
    return Hud::ModuleStates{.chat = runtime.chat,
                             .chaosMix = runtime.chaosMix,
                             .items = runtime.items,
                             .castle = runtime.castleSiege,
                             .guild = runtime.guild,
                             .npcWindows = runtime.npcWindows,
                             .events = runtime.events,
                             .social = runtime.social,
                             .quest = runtime.quest,
                             .petWindow = runtime.petWindow,
                             .movement = runtime.movement,
                             .tables = runtime.tables,
                             .partyWindow = runtime.partyWindow,
                             .inventory = &runtime.inventoryPorts,
                             .gridNumbers = &runtime.gridNumbersPorts,
                             .trade = &runtime.tradePorts,
                             .personalShop = &runtime.personalShopPorts,
                             .keypad = &runtime.keypadPorts,
                             .commands = &runtime.commandsPorts,
                             .character = &runtime.characterPorts,
                             .dialogs = &runtime.dialogPorts,
                             .move = &runtime.movePorts,
                             .cursor = &runtime.cursorPorts,
                             .mapBanner = &runtime.mapBannerPorts};
}

CastleSiege::CastleReceiveContext CastleContextOf(const Kernel::WorldEntryResources& resources,
                                                  Session::ServerSession& session)
{
    return CastleSiege::CastleReceiveContext{
        .world = resources.world,
        .castle = resources.world.States().castleSiege,
        .chat = resources.world.States().chat,
        .random = resources.cloth.random,
        .log = resources.log,
        .measure = resources.textMeasure,
        .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
        .texts = resources.texts,
        .send = [&session](Protocol::Outgoing packet)
        { static_cast<void>(session.WorldSender().Send(std::move(packet))); },
        .answerThePanelDialog = &AnswerThePanelDialog,
        .dataRoot = resources.dataRoot,
        .tick = resources.clock != nullptr ? Kernel::TickCountMs(resources.clock->Now()) : 0U,
        .entryResources = &resources,
        .terrain = Kernel::WritableTerrainOf(resources),
        .faunaModels = Kernel::FaunaModelsOf(resources)};
}

Events::In::EventPacketContext EventContextOf(const Kernel::WorldEntryResources& resources,
                                              Session::ServerSession& session)
{
    return Events::In::EventPacketContext{
        .world = resources.world,
        .events = resources.world.States().events,
        .chat = resources.world.States().chat,
        .chaosMix = resources.world.States().chaosMix,
        .tables = resources.world.States().tables,
        .random = resources.cloth.random,
        .texts = resources.texts,
        .items = resources.items,
        .measure = resources.textMeasure,
        .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
        .tickCount = resources.clock != nullptr ? Kernel::TickCountMs(resources.clock->Now()) : 0U,
        .playerSkeleton = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId),
        .models = &resources.models,
        .send = [&session](Protocol::Outgoing outgoing)
        { static_cast<void>(session.WorldSender().Send(std::move(outgoing))); },
        .dataRoot = resources.dataRoot,
        .terrain = Kernel::WritableTerrainOf(resources)};
}

SessionPublisher::SessionPublisher(Session::ServerSession& session) : m_session(session) {}

void SessionPublisher::PublishWorldEntry()
{
    m_session.PublishWorldEntry();
}

void SessionPublisher::ConfirmTeleport()
{
    Movement::Out::ConfirmTeleport(m_session.WorldSender());
}

void SessionPublisher::RequestCrywolfState()
{
    Movement::Out::RequestCrywolfState(m_session.WorldSender());
}
} // namespace Client::Session
