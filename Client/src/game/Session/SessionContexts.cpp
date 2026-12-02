#include "Session/SessionContexts.h"

#include "Kernel/FaithfulPacer.h"
#include "Core/IClock.h"
#include "Core/PixelSize.h"
#include "Models/Cloth.h"
#include "Models/IModelLibrary.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Outgoing.h"
#include "CastleSiege/CastleSiegeReceive.h"
#include "Chat/ChatReceive.h"
#include "Events/In/EventPackets.h"
#include "FrontEnd/Out/SessionRequests.h"
#include "Guild/GuildPanels.h"
#include "Guild/GuildReceive.h"
#include "Movement/Out/MovementRequests.h"
#include "Npc/Out/NpcRequests.h"
#include "Session/ServerSession.h"
#include "Kernel/WorldEntryResources.h"
#include "Tables/PlayerModels.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

namespace Client::Session
{
namespace
{
// Without a window to measure, the original's 640x480.
constexpr Core::PixelSize ScreenWithoutAWindow{640, 480};
} // namespace

Kernel::WorldEntryResources WithTheSession(const Kernel::WorldEntryResources& resources, App::ServerSession& session)
{
    Kernel::WorldEntryResources bound = resources;
    bound.requestCastleSiegeState = [&session] { Movement::Out::RequestCastleSiegeState(session.WorldSender()); };
    bound.sendNpcWindowPacket = [&session](Protocol::Outgoing packet)
    { return session.WorldSender().Send(std::move(packet)); };
    bound.sendWindowClose = [&session] { Npc::Out::SendWindowClose(session.WorldSender()); };
    bound.sendGamePacket = [&session](Protocol::Outgoing outgoing)
    { static_cast<void>(session.WorldSender().Send(std::move(outgoing))); };
    return bound;
}

Chat::ChatReceiveContext ChatContextOf(const Kernel::WorldEntryResources& resources, App::ServerSession& session)
{
    const Protocol::FrontEnd::CharacterEntry* chosen = session.ChosenCharacter();
    return Chat::ChatReceiveContext{.world = resources.world,
                                    .random = resources.cloth.random,
                                    .measure = resources.textMeasure,
                                    .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
                                    .scene = resources.scene ? resources.scene() : std::nullopt,
                                    .texts = resources.texts,
                                    .chosenSlot =
                                        chosen != nullptr ? std::optional<std::uint8_t>(chosen->slot) : std::nullopt,
                                    .talkToTheGuildMaster = &Guild::TalkToTheGuildMaster,
                                    .addTheGuildNotice = &Guild::AddTheNoticeToTheGuildWindow,
                                    .requestServerList = [&session]
                                    { FrontEnd::Out::ResendServerListRequest(session.WorldSender(), session.Log()); },
                                    .rooms = &session,
                                    .worldEntry = &resources};
}

Guild::GuildReceiveContext GuildContextOf(const Kernel::WorldEntryResources& resources, App::ServerSession& session)
{
    const std::uint32_t now =
        resources.clock != nullptr
            ? static_cast<std::uint32_t>(
                  std::chrono::duration_cast<std::chrono::milliseconds>(resources.clock->Now()).count())
            : 0U;
    return Guild::GuildReceiveContext{.world = resources.world,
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

CastleSiege::CastleReceiveContext CastleContextOf(const Kernel::WorldEntryResources& resources,
                                                  App::ServerSession& session)
{
    return CastleSiege::CastleReceiveContext{
        .world = resources.world,
        .random = resources.cloth.random,
        .log = resources.log,
        .measure = resources.textMeasure,
        .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
        .texts = resources.texts,
        .send = [&session](Protocol::Outgoing packet)
        { static_cast<void>(session.WorldSender().Send(std::move(packet))); },
        .answerThePanelDialog = &Guild::AnswerThePanelDialog,
        .dataRoot = resources.dataRoot,
        .tick = resources.clock != nullptr ? Kernel::TickCountMs(resources.clock->Now()) : 0U,
        .entryResources = &resources,
        .terrain = Kernel::WritableTerrainOf(resources),
        .faunaModels = Kernel::FaunaModelsOf(resources)};
}

Events::EventPacketContext EventContextOf(const Kernel::WorldEntryResources& resources, App::ServerSession& session)
{
    return Events::EventPacketContext{.world = resources.world,
                                      .random = resources.cloth.random,
                                      .texts = resources.texts,
                                      .items = resources.items,
                                      .measure = resources.textMeasure,
                                      .screen = resources.screen ? resources.screen() : ScreenWithoutAWindow,
                                      .tickCount =
                                          resources.clock != nullptr ? Kernel::TickCountMs(resources.clock->Now()) : 0U,
                                      .playerSkeleton = resources.models.SkeletonOf(Tables::PlayerSkeletonModelId),
                                      .models = &resources.models,
                                      .send = [&session](Protocol::Outgoing outgoing)
                                      { static_cast<void>(session.WorldSender().Send(std::move(outgoing))); },
                                      .dataRoot = resources.dataRoot,
                                      .terrain = Kernel::WritableTerrainOf(resources)};
}

SessionPublisher::SessionPublisher(App::ServerSession& session) : m_session(session) {}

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
