#include "Movement/GateCheck.h"

#include "Maps/MapId.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"
#include "Movement/GateCheckState.h"
#include "Movement/GateDecision.h"
#include "Kernel/CharacterClass.h"
#include "Tables/ItemCode.h"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Movement
{
namespace
{
namespace Codes = Tables::ItemCodes;

// Types, gates and texts of 0x59a08b..0x59a46d (06 § Los cambios de mapa).
constexpr Tables::ItemCode Uniria = Codes::HornOfUnilia;
constexpr Tables::ItemCode Dinorant = Codes::HornOfDinorant;
constexpr Tables::ItemCode DarkHorse = Codes::DarkHorse;
constexpr Tables::ItemCode Fenrir = Codes::HornOfDoom;
constexpr Tables::ItemCode FirstWings = Tables::FirstCodeOf(Tables::ItemGroup::Wings);
constexpr Tables::ItemCode LastWings = Codes::WingsOfDarkness;
constexpr Tables::ItemCode Cape = Codes::CapeOfLord;
constexpr std::size_t SilentLowLevelGate = 28;
constexpr std::size_t FirstAtlansGate = 45;
constexpr std::size_t LastAtlansGate = 49;
constexpr std::size_t FirstAdditionalAtlansGate = 55;
constexpr std::size_t LastAdditionalAtlansGate = 56;
constexpr std::size_t FirstIcarusGate = 62;
constexpr std::size_t LastIcarusGate = 65;
constexpr std::uint16_t AtlansMountText = 261;
constexpr std::uint16_t IcarusFlightText = 263;
constexpr std::uint16_t RequiredLevelText = 350;
constexpr std::uint16_t IcarusUniriaText = 569;
constexpr std::uint8_t LevelWaitSteps = 50;
constexpr std::uint32_t TeleportCooldownMs = 3000;

std::uint16_t RequiredLevel(const Tables::GateRecord& gate, std::uint8_t characterClass)
{
    const Kernel::CharacterClass baseClass = Kernel::BaseClassOf(characterClass);
    return baseClass == Kernel::CharacterClass::MagicGladiator || baseClass == Kernel::CharacterClass::DarkLord
               ? static_cast<std::uint16_t>(gate.level * 2 / 3)
               : gate.level;
}

bool Contains(const Tables::GateRecord& gate, const GateCheckState& state)
{
    return gate.flag == 1 && Maps::MapId{gate.map} == state.map && state.x >= gate.x1 && state.y >= gate.y1 &&
           state.x <= gate.x2 && state.y <= gate.y2;
}

bool IsAtlansMount(Tables::ItemCode mount)
{
    return mount >= Uniria && mount <= Dinorant;
}

bool CanFly(const GateCheckState& state)
{
    return (Tables::ItemCode{state.wings} >= FirstWings && Tables::ItemCode{state.wings} <= LastWings) ||
           Tables::ItemCode{state.wings} == Cape || Tables::ItemCode{state.mount} == Dinorant ||
           Tables::ItemCode{state.mount} == DarkHorse || Tables::ItemCode{state.mount} == Fenrir;
}

// These warnings do not write the counter: 0x59ad7d closes the record and goes on with the next gate.
bool AppendEquipmentWarnings(GateDecision& decision, std::size_t index, const GateCheckState& state,
                             std::uint16_t requiredLevel)
{
    const bool isAtlans = (index >= FirstAtlansGate && index <= LastAtlansGate) ||
                          (index >= FirstAdditionalAtlansGate && index <= LastAdditionalAtlansGate);
    if (isAtlans && (IsAtlansMount(Tables::ItemCode{state.mount}) ||
                     (state.alternateMountActive && IsAtlansMount(Tables::ItemCode{state.alternateMount}))))
    {
        decision.warnings.push_back({AtlansMountText, std::nullopt});
        return true;
    }
    if (index < FirstIcarusGate || index > LastIcarusGate)
    {
        return false;
    }
    if (!CanFly(state))
    {
        decision.warnings.push_back({IcarusFlightText, std::nullopt});
        if (state.level < requiredLevel)
        {
            decision.warnings.push_back({RequiredLevelText, requiredLevel});
        }
        return true;
    }
    if (Tables::ItemCode{state.mount} == Uniria)
    {
        decision.warnings.push_back({IcarusUniriaText, std::nullopt});
        return true;
    }
    return false;
}

// true when the counter would change: the other gates can no longer produce ordinary effects.
bool CheckEligibleGate(GateDecision& decision, std::size_t index, const Tables::GateRecord& gate,
                       const GateCheckState& state, bool& warpPending)
{
    const std::uint16_t requiredLevel = RequiredLevel(gate, state.characterClass);
    if ((index == SilentLowLevelGate && state.level < requiredLevel) ||
        AppendEquipmentWarnings(decision, index, state, requiredLevel))
    {
        return false;
    }
    if (state.level < requiredLevel)
    {
        decision.warnings.push_back({RequiredLevelText, requiredLevel});
        decision.waitSteps = LevelWaitSteps;
        return true;
    }
    if (!state.requestBlocked && !warpPending && state.elapsedMs >= TeleportCooldownMs)
    {
        decision.request = static_cast<std::uint8_t>(index);
        return true;
    }
    // 0x59abdc/0x59abfa: rejecting the request clears pending even before another overlapping gate.
    decision.clearWarpPending = true;
    warpPending = false;
    return false;
}
} // namespace

GateDecision CheckGate(std::size_t index, const Tables::GateRecord& gate, const GateCheckState& state)
{
    GateDecision decision;
    if (index >= Tables::GateCount || state.warpCounter != 0 || state.heroGateBlocked || !Contains(gate, state))
    {
        return decision;
    }
    bool warpPending = state.warpPending;
    static_cast<void>(CheckEligibleGate(decision, index, gate, state, warpPending));
    return decision;
}

GateDecision GateCheck(const Tables::GateTable& table, const GateCheckState& state)
{
    GateDecision decision;
    if (state.warpCounter != 0 || state.heroGateBlocked)
    {
        return decision;
    }
    bool warpPending = state.warpPending;
    for (std::size_t index = 0; index < Tables::GateCount && index < table.Count(); ++index)
    {
        const auto gate = Tables::ReadGateRecord(table, index);
        if (gate && Contains(*gate, state) && CheckEligibleGate(decision, index, *gate, state, warpPending))
        {
            break;
        }
    }
    return decision;
}
} // namespace Client::Movement
