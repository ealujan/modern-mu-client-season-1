#include "Events/Crywolf/In/CrywolfPackets.h"

#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Effects/ModelEffects.h"
#include "Events/Crywolf/CrywolfContract.h"
#include "Events/In/EventPackets.h"
#include "Kernel/ActorState.h"
#include "Kernel/CameraTour.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldMap.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Models/Animation.h"
#include "Models/IModelLibrary.h"
#include "Models/LogicalAccess.h"
#include "Models/ModelId.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Movement/Movement.h"
#include "Tables/PlayerActions.h"
#include "Terrain/WorldTerrain.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace Client::Events::Crywolf::In
{
namespace
{
namespace Events = Protocol::Events;
using Applied = Core::Expected<void, std::string>;

// 0x42febf..0x42fef5: what the end stage leaves in 0x6c73dc with the peace state and, with any state but the war
// one, in 0x6c73f8.
constexpr std::int32_t CrywolfPeaceCounter = 0xb;
constexpr std::int32_t CrywolfFightTime = 0x186;
// 0x42ff3f..0x42ff75: the states with their light; another leaves the buffer unwritten.
constexpr std::uint8_t LastLitCrywolfState = Events::CrywolfWarState;
// 0x4e1010: the BD 03 results, the level from which 0 gives 0x3a (0x4e1144), the first altar key (0x4e11b7) and the
// sitting action (0x4e11cc).
constexpr std::uint8_t ContractFailed = 0;
constexpr std::uint8_t ContractSigned = 1;
constexpr std::int32_t ContractLevel = 0x15e;
constexpr std::int32_t FirstAltarKey = 0x13c;
using Tables::SittingAction;
// 0x4303c0: the map 0x22, which the BD 04 tests with the started stage (0x4359f0).
using Maps::CrywolfMap;
// 0x437620: five places (0x6c73e4..0x6c73f4, 0x723a30..0x723a34 and 0x7239f8..0x723a2e).
constexpr std::size_t CrywolfRankingPlaces = 5;

class Applier
{
public:
    explicit Applier(const Client::Events::In::EventPacketContext& context) : m_context(context), m_world(context.world)
    {
    }

    Core::Expected<Client::Events::In::EventPacketResult, std::string> Apply(const Events::CrywolfPacket& packet)
    {
        auto applied = std::visit([this](const auto& value) { return On(value); }, packet);
        if (!applied.HasValue())
            return Core::Unexpected(std::move(applied).Error());
        return std::move(m_result);
    }

private:
    // Where the original reads or writes outside its tables and goes on (EventPacketResult::discarded).
    Applied Discard(std::string reason)
    {
        m_result.discarded = std::move(reason);
        return {};
    }

    // ----- BD 00 (0x4e5965): 0x42fe80(pkt[4], pkt[5]) and 0x4033b0(pkt[5]) on [0x6e5904].

    Applied On(const Events::CrywolfState& packet)
    {
        // With a state above 2 (Q-C1328) the rest is dropped, 0x4033b0 too.
        if (auto changed = ChangeTheCrywolfState(packet.state, packet.stage); !changed.HasValue() || m_result.discarded)
            return changed;
        // 0x4033b0: +0x154 of the camera tour, which starts with 2 (Events/Crywolf/CameraTour.h).
        m_world.CameraTour().stage = packet.stage;
        return {};
    }

    // 0x42fe80(estado, etapa).
    Applied ChangeTheCrywolfState(std::uint8_t state, std::uint8_t stage)
    {
        Kernel::CrywolfGlobals& crywolf = m_world.Crywolf();
        Kernel::CrywolfInterface& ui = crywolf.ui;
        if (crywolf.state == state && crywolf.stage == stage)
            return {};
        crywolf.stage = stage;
        if (stage == Events::CrywolfStartStage)
            ui.byte723bec = 1;
        else
        {
            ui.byte723a3d = 0;
            if (stage == Events::CrywolfEndStage)
            {
                // 0x42febf..0x42fef5: 0x6c73e4..0x6c73f4 at −1 and, except with state 2, the notice.
                for (std::size_t index = 1; index < ui.dwords6c73e0.size(); ++index)
                    ui.dwords6c73e0[index] = -1;
                if (state != Events::CrywolfWarState)
                {
                    ui.message = 1;
                    if (state == Events::CrywolfPeaceState)
                        ui.dword6c73dc = CrywolfPeaceCounter;
                    ui.dword6c73f8 = CrywolfFightTime;
                }
            }
            else if (stage == Events::CrywolfEndCycleStage)
                ResetTheCrywolfInterface(m_world);
        }
        if (crywolf.state == state)
            return {};
        crywolf.state = state;
        if (state > LastLitCrywolfState)
            return Discard(std::format("0x42ff81: con el estado {} de Crywolf, 0x5f8f40 y 0x5f8390 leen el buffer de "
                                       "la pila sin escribir (Q-C1328)",
                                       static_cast<int>(state)));
        // Elsewhere the state only waits for the entry to Crywolf, which loads its files (Session/MapLoad.cpp).
        if (m_world.CurrentMap() != CrywolfMap)
            return {};
        return ReloadTheCrywolfTerrain(state);
    }

    // 0x42ff16..0x42ffe8: Crywolf's light and .att (the original's, of whatever map: Q-C1340), with the map's "World%d"
    // folder + 1 (0x6c7330, without the guard of 0x61a560): TerrainLight, TerrainLight1 or TerrainLight2 by the state
    // (0x6c72e8, 0x6c73fc and 0x6c72fc) and EncTerrain<map + 1>.att, <map · 10 + 0xb> or <map · 10 + 0xc> (0x6c7314).
    // Neither checks what the loader returns: a missing file leaves the fatal notice and what was there before.
    Applied ReloadTheCrywolfTerrain(std::uint8_t state)
    {
        if (m_context.dataRoot.empty())
            return Core::Unexpected(std::format("0x42ff81: la luz y el .att de World{} con el estado {} de Crywolf "
                                                "se leen de la carpeta Data, que no llegó",
                                                Maps::Number(m_world.CurrentMap()) + 1, static_cast<int>(state)));
        static constexpr std::array<std::string_view, 3> LightNames{"TerrainLight", "TerrainLight1", "TerrainLight2"};
        const Maps::MapId map = m_world.CurrentMap();
        const std::string folder = std::format("World{}", Maps::Number(map) + 1);
        if (m_context.terrain == nullptr)
            return Core::Unexpected(
                std::format("0x42ff81: no hay terreno para la luz y el .att de World{}", Maps::Number(map) + 1));
        Terrain::WorldTerrain& terrain = *m_context.terrain;
        std::optional<std::string>& fatal = m_world.FatalDataMessage();
        if (auto light = Terrain::ReloadWorldTerrainLight(m_context.dataRoot, folder, LightNames[state],
                                                          static_cast<std::uint8_t>(map), terrain, fatal);
            !light.HasValue())
            return light;
        const std::int32_t number =
            state == Events::CrywolfPeaceState ? Maps::Number(map) + 1 : Maps::Number(map) * 10 + 0xa + state;
        return Terrain::ReloadWorldTerrainAttributes(m_context.dataRoot, folder, number, terrain, fatal);
    }

    // ----- BD 02 (0x4e5990 → 0x4e0fe0 → 0x430000): the light and the five altars, in any map and stage.

    Applied On(const Events::CrywolfAltars& packet)
    {
        Kernel::CrywolfInterface& ui = m_world.Crywolf().ui;
        ui.light = packet.light;
        ui.altars = packet.altars;
        return {};
    }

    // ----- BD 03 (0x4e59a5 → 0x4e1010): the contract result, in any map; 0x435b00 and 0x435ad0 check the stage and the
    // map.

    Applied On(const Events::CrywolfContract& packet)
    {
        constexpr std::uint32_t SittingFlag = 0x200000;
        Kernel::ActorState& hero = m_world.Hero();
        if (packet.result == ContractFailed)
        {
            // 0x4e1050..0x4e106e: the hero stands up.
            hero.flags7c &= ~SittingFlag;
            // 0x4e1071..0x4e1142: the level (+0xe) with the own record open.
            std::int32_t level = 0;
            {
                const Models::LogicalAccess own(m_world.OwnRecordDepth(), m_context.random,
                                                Models::OwnRecordCloseRandoms);
                level = m_world.OwnCharacter().level;
            }
            if (level >= ContractLevel)
                return Crywolf::ShowTheContractMessage(m_world, m_world.CurrentMap(), m_context.texts,
                                                       {.message = Crywolf::ContractLevelMessage});
            if (auto shown = Crywolf::ShowTheContractMessage(m_world, m_world.CurrentMap(), m_context.texts,
                                                             {.message = Crywolf::ContractFailedMessage});
                !shown.HasValue())
                return shown;
            return Crywolf::ShowTheContractMessage(m_world, m_world.CurrentMap(), m_context.texts,
                                                   {.message = Crywolf::ContractFailedSecondMessage, .line = 1});
        }
        if (packet.result != ContractSigned)
            return {};
        // 0x4e119b..0x4e11d9: the two lines, the key's altar, the hero seated and its action 0xca.
        if (auto shown = Crywolf::ShowTheContractMessage(m_world, m_world.CurrentMap(), m_context.texts,
                                                         {.message = Crywolf::ContractSignedMessage});
            !shown.HasValue())
            return shown;
        if (auto shown = Crywolf::ShowTheContractMessage(m_world, m_world.CurrentMap(), m_context.texts,
                                                         {.message = Crywolf::ContractSignedSecondMessage, .line = 1});
            !shown.HasValue())
            return shown;
        // 0x4e11b5..0x4e11c2: the key − 0x13c with no bound (Q-C1347).
        const std::int32_t altar = static_cast<std::int32_t>(packet.key) - FirstAltarKey;
        if (!Crywolf::SetTheAltar(m_world, m_world.CurrentMap(), altar, packet.value))
            return Discard(std::format("0x435aeb: el altar {} (la clave {:#x} − 0x13c) escribe fuera de "
                                       "0x6c73cc..0x6c73d0 (Q-C1347)",
                                       altar, packet.key));
        hero.flags7c |= SittingFlag;
        // 0x4ea036..0x4ea054: the actions of the model of the hero's type (+2), Player.bmd or the transformed one's.
        const auto* skeleton =
            m_context.models != nullptr ? m_context.models->SkeletonOf(Models::ModelId{hero.type}) : nullptr;
        if (skeleton == nullptr)
            return Core::Unexpected(std::format("0x4e11d9: 0x4ea030 sienta al héroe (0xca) con las acciones del modelo "
                                                "{:#x}, que no está cargado",
                                                hero.type));
        Models::SetAction(hero.animation, *skeleton, SittingAction);
        // 0x4e11e1..0x4e15bd: C1 05 18 with the hero's heading (+0x24) and 0x82.
        const auto direction = Protocol::Movement::DirectionFromAngle(hero.angles.z);
        if (!direction.HasValue())
            return Core::Unexpected(std::string("0x4e1275: el ángulo del héroe está fuera del perfil de ftol"));
        if (!m_context.send)
            return Core::Unexpected(std::string("0x4e11e1: el C1 05 18 del contrato sin el send() de la sesión"));
        m_context.send(Protocol::Movement::WriteAction(direction.Value(), Protocol::Movement::SittingAction));
        return {};
    }

    // ----- BD 0C (0x4e59d6 → 0x4e15f0 → 0x430040).

    Applied On(const Events::CrywolfUnported& packet)
    {
        if (packet.bytes.size() < 10)
            return Discard("0x4e15f0: BD0C lee pkt6..9 fuera del paquete");
        const auto selector = std::to_integer<std::uint8_t>(packet.bytes[6]);
        const auto x = std::to_integer<std::uint8_t>(packet.bytes[8]);
        const auto y = std::to_integer<std::uint8_t>(packet.bytes[9]);
        const std::int32_t subtype = selector == 0x7a || selector == 0x74 ? 2 : selector == 0xb7 ? 1 : 0;
        const glm::vec3 target{static_cast<float>(x) * 100.0f, static_cast<float>(y) * 100.0f, 100};
        glm::vec3 position = target;
        position.z = 800;
        if (subtype == 0)
            position.x -= 800;
        else if (subtype == 1)
            position.x += 800;
        else
            position.y += 800;
        static_cast<void>(m_world.Map().effects.CreateCrywolfMissile({.type = 0xee,
                                                                      .position = position,
                                                                      .angles = target,
                                                                      .light = m_world.Hero().light,
                                                                      .subtype = subtype,
                                                                      .owner = &m_world.Hero()}));
        return {};
    }

    // ----- BD 04 (0x4e59ba → 0x435a20): with stage 4 in 34, pkt[4], the minutes and GetTickCount.

    Applied On(const Events::CrywolfTimer& packet)
    {
        Kernel::CrywolfGlobals& crywolf = m_world.Crywolf();
        if (crywolf.stage != Events::CrywolfStartStage || m_world.CurrentMap() != CrywolfMap)
            return {};
        crywolf.ui.dwords723bdc[2] = packet.value4;
        crywolf.ui.dwords723bdc[3] = packet.minutes;
        crywolf.ui.dword7239f4 = static_cast<std::int32_t>(m_context.tickCount);
        crywolf.ui.byte723bf8 = 1;
        return {};
    }

    // ----- BD 05 (0x4e59eb → 0x435a70): with stage 3 or 4 in 34, pkt[8] in 0x723bd8; the bar turns on with the dword
    // above 0 and off with 0 or less (0x435a96..0x435ab5), and the dword goes to 0x6c73d4 (0x436590).

    Applied On(const Events::CrywolfBoss& packet)
    {
        Kernel::CrywolfGlobals& crywolf = m_world.Crywolf();
        if (!Crywolf::InTheCrywolfDefense(m_world.Crywolf(), m_world.CurrentMap()))
            return {};
        Kernel::CrywolfInterface& ui = crywolf.ui;
        ui.dword723bd8 = packet.count;
        if (packet.life > 0)
        {
            if (ui.byte723a3d == 0)
                ui.byte723a3d = 1;
        }
        else if (ui.byte723a3d == 1)
            ui.byte723a3d = 0;
        ui.dword6c73d4 = packet.life;
        return {};
    }

    // ----- BD 07 (0x4e5a09 → 0x437600): the rank and the experience, in any map.

    Applied On(const Events::CrywolfRank& packet)
    {
        Kernel::CrywolfInterface& ui = m_world.Crywolf().ui;
        ui.byte723bed = packet.rank;
        ui.dword723bf0 = packet.experience;
        return {};
    }

    // ----- BD 08 (0x4e5a39 → 0x4e1680 → 0x437620 per record): the place's points, class and name, and the results
    // window. The place is the record's byte with no bound: with 5 or more it writes outside the three tables
    // (Q-C1341), and MuRet drops from that record on; the earlier ones stay written.

    Applied On(const Events::CrywolfRanking& packet)
    {
        Kernel::CrywolfInterface& ui = m_world.Crywolf().ui;
        for (const Events::CrywolfRankingEntry& entry : packet.entries)
        {
            if (entry.place >= CrywolfRankingPlaces)
                return Discard(std::format("0x437632: el lugar {} de los resultados de Crywolf escribe fuera de "
                                           "0x6c73e4, 0x723a30 y 0x7239f8 (Q-C1341)",
                                           static_cast<int>(entry.place)));
            const std::size_t place = entry.place;
            ui.dwords6c73e0[place + 1] = entry.score;
            ui.rankingClasses[place] = entry.classByte;
            std::copy(entry.name.begin(), entry.name.end(), ui.rankingNames[place].begin());
            ui.rankingNames[place][entry.name.size()] = '\0';
            // The results opened: the original's button until their document draws it.
            if (ui.byte723bf9 != 1)
                ++ui.resultsOpenings;
            ui.byte723bf9 = 1;
        }
        return {};
    }

    // ----- BD 09 (0x4e5a25): pkt[4] to 0x7d2dc9d, the chaos box's "+ n%" (0x5ff2f2).

    Applied On(const Events::CrywolfChaosBox& packet)
    {
        m_context.chaosMix.field7d2dc9d = packet.value;
        return {};
    }

    const Client::Events::In::EventPacketContext& m_context;
    Kernel::WorldState& m_world;
    Client::Events::In::EventPacketResult m_result{};
};
} // namespace

Core::Expected<Client::Events::In::EventPacketResult, std::string>
ApplyCrywolfPacket(const Protocol::Events::CrywolfPacket& packet, const Client::Events::In::EventPacketContext& context)
{
    return Applier(context).Apply(packet);
}

void ResetTheCrywolfInterface(Kernel::WorldState& world)
{
    Kernel::CrywolfInterface& ui = world.Crywolf().ui;
    ui.float723a40 = 0.0f;
    ui.byte723ca0 = 0;
    ui.dwords723bdc = {};
    ui.dword7239f4 = -1;
    ui.dword6c73dc = 0x0a;
    // 0x42fdf8: the arrival's chosen NPC (0x6c8e54), which belongs to GameMovementState.
    world.ChosenNpc().index = -1;
    ui.dword6c73d8 = 1;
    ui.byte723bec = 0;
    // 0x42fe0d: only the first of the six.
    ui.dwords6c73e0[0] = -1;
    ui.byte723a3d = 0;
    ui.message = -1;
    ui.byte723a44 = 0;
    ui.dword723bd8 = 0;
    ui.dword6c73d4 = 0x64;
    world.Crywolf().state = Events::CrywolfPeaceState;
    world.Crywolf().stage = Events::CrywolfNoStage;
    ui.light = 0;
    // 0x42fe41: 0x6c8e2c, the second of the chosen targets.
    world.SelectedTargets()[1] = -1;
}
} // namespace Client::Events::Crywolf::In
