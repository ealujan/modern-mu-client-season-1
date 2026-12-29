#include "CastleSiege/SiegeBattleUi.h"
#include "Kernel/ActorSearch.h"
#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Crt/CrtRandom.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Maps/MapId.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Outgoing.h"
#include "Protocol/CastleSiege/SiegeControls.h"
#include "Models/LogicalAccess.h"
#include "Kernel/ActorState.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Ui/GameUiContext.h"
#include "Kernel/GuildDirectory.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "CastleSiege/SiegeBattleUiState.h"
#include "CastleSiege/SiegeBoxes.h"
#include "CastleSiege/SiegeView.h"
#include "CastleSiege/SiegePanelState.h"
#include "Tables/SkillId.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
constexpr Maps::MapId CastleMap = Maps::CastleSiegeMap;
constexpr std::uint32_t OpenGateFlag = 0x20000;
constexpr std::uint8_t Master = 0x80;
constexpr std::uint8_t Assistant = 0x40;
constexpr std::uint8_t BattleMaster = 0x20;
constexpr std::uint8_t NoGuild = 0xff;
constexpr std::size_t MemberReservation = 1600;
using Tables::FirstSiegeSkill;
using Tables::LastSiegeSkill;

bool HasBattleRole(const Kernel::WorldState& world, const Kernel::ActorState& hero, bool guildRequired)
{
    const bool role = hero.byte360 == 6 || hero.byte360 == 7 || hero.byte360 == 8 || hero.byte360 == 12;
    return world.CastleFlags().siegeActive && role && hero.guildStatus != 0 &&
           (!guildRequired || static_cast<std::int16_t>(hero.word1f2) >= 0);
}

std::int32_t SkillIndex(Kernel::WorldState& world, Crt::CrtRandom& random, std::uint32_t skill)
{
    const Models::LogicalAccess access(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
    constexpr std::size_t OwnSkillSlots = 64;
    for (std::size_t index = 0; index < OwnSkillSlots; ++index)
    {
        if (world.OwnCharacter().SkillAt(index) == skill)
            return static_cast<std::int32_t>(index);
    }
    return 0;
}

bool SkillForPost(std::uint32_t skill, const Kernel::ActorState& hero, bool initialize)
{
    if (hero.guildStatus == Master)
        return skill == 0x46 || skill == 0x47 || ((hero.characterClass & 7u) == 4 && skill == LastSiegeSkill);
    if (hero.guildStatus == Assistant)
        return skill == 0x46 || skill == 0x47;
    return !initialize && hero.guildStatus == BattleMaster && FirstSiegeSkill <= skill && skill <= 0x45;
}

Core::Expected<std::uint8_t, std::string> SkillCost(const Ui::GameUiContext& context)
{
    const Kernel::ActorState& hero = context.world.Hero();
    const Models::LogicalAccess access(context.world.SkillDepths()[hero.byte371], context.random, 60);
    if (context.skills == nullptr)
        return Core::Unexpected(std::string("0x65243e: sin Skill.bmd para la habilidad del asedio"));
    const auto record = context.skills->Record(hero.byte371);
    if (!record)
        return Core::Unexpected(std::string("0x65243e: falta el registro de la habilidad del asedio"));
    return std::to_integer<std::uint8_t>((*record)[0x33]);
}

bool InsideInclusive(std::int32_t x, std::int32_t y, std::int32_t left, std::int32_t top, std::int32_t right,
                     std::int32_t bottom)
{
    return left <= x && x <= right && top <= y && y <= bottom;
}

void ConsumeLeft(Kernel::WorldState& world)
{
    world.Mouse().pendingClick = false;
    world.Mouse().leftHeld = false;
}

Core::Expected<void, std::string> Send(const Ui::GameUiContext& context, Protocol::Outgoing packet)
{
    if (context.requests == nullptr)
        return Core::Unexpected(std::string("Castle Siege: sin cable para el paquete de la ventana"));
    context.requests->SendGamePacket(std::move(packet));
    return {};
}

Core::Expected<void, std::string> CloseGate(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    context.world.Panels().delegated.siegeGate = 0;
    castle.siegeBattleUi.gateKey = 0;
    return Send(context, Protocol::Session::WriteWindowClose());
}

Core::Expected<void, std::string> CloseWeapon(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    context.world.Panels().delegated.siegeWeapon = 0;
    castle.siegeBattleUi.weaponChoice = 0;
    return Send(context, Protocol::Session::WriteWindowClose());
}

// The layer's zone as its document last laid it out, or the original's box.
Ui::Rect Zone(const CastleSiegeState& castle, SiegeLayer layer, std::string_view zone, Ui::Rect original,
              int index = -1)
{
    return Ui::ZoneOr(castle.siegeZones.at(static_cast<std::size_t>(layer)), zone, index, original);
}

bool IsInside(std::int32_t x, std::int32_t y, const Ui::Rect& box)
{
    return box.x <= x && x < box.x + box.width && box.y <= y && y < box.y + box.height;
}

bool IsInsideWithEdges(std::int32_t x, std::int32_t y, const Ui::Rect& box)
{
    return InsideInclusive(x, y, box.x, box.y, box.x + box.width, box.y + box.height);
}

Core::Expected<void, std::string> StepWeapon(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    const std::uint8_t mode = context.world.Panels().delegated.siegeWeapon;
    if (mode == 0)
        return {};
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    if (IsInside(x, y, Zone(castle, SiegeLayer::Weapon, "ventana", SiegeWindowBox)))
        context.world.GameUi().mouseOnUi = 1;
    const std::int32_t count = mode == 1 ? 3 : mode == 2 ? 2 : 0;
    const auto choice = [&castle, mode](std::int32_t index)
    { return Zone(castle, SiegeLayer::Weapon, "arma", SiegeChoiceBox(mode, index), index); };
    for (std::int32_t index = 0; index < count; ++index)
    {
        if (context.world.Mouse().pendingClick && IsInsideWithEdges(x, y, choice(index)))
        {
            castle.siegeBattleUi.weaponChoice = static_cast<std::uint8_t>(index + 1);
            ConsumeLeft(context.world);
        }
    }
    if (count != 0 && context.world.Mouse().pendingClick && IsInsideWithEdges(x, y, choice(count)))
    {
        castle.siegeBattleUi.weaponChoice = static_cast<std::uint8_t>(count + 1);
        ConsumeLeft(context.world);
    }
    if (context.world.Mouse().pendingClick && castle.siegeBattleUi.weaponChoice != 0 &&
        IsInsideWithEdges(x, y, Zone(castle, SiegeLayer::Weapon, "accion-clic", SiegeWeaponActionBox)))
    {
        auto sent = Send(context, Protocol::CastleSiege::WriteWeapon(castle.siegeBattleUi.weaponKey,
                                                                     castle.siegeBattleUi.weaponChoice));
        if (!sent.HasValue())
            return sent;
        if (auto closed = CloseWeapon(context, castle); !closed.HasValue())
            return closed;
    }
    if (context.world.Mouse().pendingClick && IsInside(x, y, Zone(castle, SiegeLayer::Weapon, "cerrar", SiegeCloseBox)))
    {
        ConsumeLeft(context.world);
        return CloseWeapon(context, castle);
    }
    return {};
}

Core::Expected<void, std::string> StepGate(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    if (context.world.Panels().delegated.siegeGate == 0)
        return {};
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    if (IsInside(x, y, Zone(castle, SiegeLayer::Gate, "ventana", SiegeWindowBox)))
        context.world.GameUi().mouseOnUi = 1;
    if (context.world.Mouse().pendingClick &&
        IsInside(x, y, Zone(castle, SiegeLayer::Gate, "accion-clic", SiegeGateActionBox)))
    {
        ConsumeLeft(context.world);
        auto sent =
            Send(context, Protocol::CastleSiege::WriteGate(castle.siegeBattleUi.gateState != OpenGateFlag ? 1 : 0,
                                                           castle.siegeBattleUi.gateKey));
        if (!sent.HasValue())
            return sent;
        return CloseGate(context, castle);
    }
    if (context.world.Mouse().pendingClick && IsInside(x, y, Zone(castle, SiegeLayer::Gate, "cerrar", SiegeCloseBox)))
    {
        ConsumeLeft(context.world);
        return CloseGate(context, castle);
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> RefreshTheSiegePanel(CastleSiegeState& castle, const Kernel::GuildDirectory& guild,
                                                       Maps::MapId map)
{
    if (map != CastleMap)
    {
        castle.siegePanelKind.reset();
        castle.siegePanel = CastleSiege::SiegePanelState{};
        return {};
    }
    const std::uint8_t post = guild.heroGuildStatus;
    std::uint8_t kind = 1;
    if (post == NoGuild)
        kind = 0;
    else if (post == Master)
    {
        if (guild.heroGuildIndex < 0 || static_cast<std::size_t>(guild.heroGuildIndex) >= Kernel::GuildTableSize)
            return Core::Unexpected(std::format("0x412203: el gremio {} cae fuera de la tabla", guild.heroGuildIndex));
        const Kernel::GuildTableEntry& entry = guild.table[static_cast<std::size_t>(guild.heroGuildIndex)];
        if (entry.unionName[0] == '\0' || std::string_view(entry.unionName.data()) == entry.guildName.data())
            kind = 2;
    }
    else if (post != 0 && post != Assistant && post != BattleMaster)
        return {};
    if (castle.siegePanelKind == kind)
        return {};
    castle.siegePanel = CastleSiege::SiegePanelState{};
    if (kind == 2)
        castle.siegePanel.members.reserve(MemberReservation);
    castle.siegePanelKind = kind;
    return {};
}

void ReceiveSiegePanelStatus(CastleSiegeState& castle, const std::array<std::uint8_t, 4>& status, Core::Log& log)
{
    if (!castle.siegePanelKind || *castle.siegePanelKind == 0)
        return;
    if (status[0] >= CastleSiege::SiegeStatusSlots)
    {
        if (!castle.strayMarkLogged)
            log.Warning("0x4102b0/0x410580: la marca {} cae fuera de las siete de la tabla y se ignora", status[0]);
        castle.strayMarkLogged = true;
        return;
    }
    auto& slot = castle.siegePanel.status[status[0]];
    slot[3] = status[3];
    slot[0] = status[0];
    slot[1] = status[1];
    slot[2] = status[2];
    slot[4] = 100;
}

void AppendSiegePanelMember(CastleSiegeState& castle, std::uint8_t index, std::uint8_t x, std::uint8_t y)
{
    if (castle.siegePanelKind != std::uint8_t{2})
        return;
    castle.siegePanel.members.push_back({index, x, y});
    castle.siegePanel.membersHidden = 0;
}

void ResetSiegeClock(CastleSiegeState& castle)
{
    auto& clock = castle.siegeBattleUi.clock;
    clock.blink = 1;
    clock.x = 243;
    clock.y = 400;
    clock.blinkTime = 0.0f;
}
void SetSiegeClock(CastleSiegeState& castle, std::uint8_t hours, std::uint8_t minutes, std::uint32_t tick)
{
    auto& clock = castle.siegeBattleUi.clock;
    clock.hours = hours;
    clock.minutes = minutes;
    clock.tick = tick;
}
void OpenTheSiegeGate(Kernel::WorldState& world, CastleSiegeState& castle, std::uint16_t key)
{
    castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Gate)).Opened();
    castle.siegeBattleUi.gateKey = key;
    castle.siegeBattleUi.gateState = world.Actors()[Kernel::ActorWithKey(world, key)].flags78;
    world.Panels().delegated.siegeGate = 1;
}

Core::Expected<void, std::string> ApplySiegeWeaponOpen(const CastleReceiveContext& context, std::uint16_t key,
                                                       std::uint8_t mode)
{
    CastleSiegeState& castle = context.castle;
    context.world.Panels().delegated.siegeWeapon = 0;
    castle.siegeBattleUi.weaponChoice = 0;
    castle.siegeBattleUi.weaponKey = key;
    Ui::PanelRegistry panels(context.world, context.random);
    if (auto closed = panels.CloseAll(); !closed.HasValue())
        return closed;
    context.world.Panels().delegated.siegeWeapon = mode;
    castle.siegeZones.at(static_cast<std::size_t>(SiegeLayer::Weapon)).Opened();
    castle.siegeBattleUi.weaponChoice = 0;
    return {};
}

Core::Expected<void, std::string> StepTheSiegeControls(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    if (auto weapon = StepWeapon(context, castle); !weapon.HasValue())
        return weapon;
    return StepGate(context, castle);
}

void InitializeTheBattleSkill(Kernel::WorldState& world, Crt::CrtRandom& random)
{
    Kernel::ActorState& hero = world.Hero();
    if (!HasBattleRole(world, hero, false))
        return;
    std::uint32_t selected = FirstSiegeSkill;
    for (std::uint32_t skill = FirstSiegeSkill; skill <= LastSiegeSkill; ++skill)
    {
        if (SkillIndex(world, random, skill) > 0 && SkillForPost(skill, hero, true))
        {
            selected = skill;
            break;
        }
    }
    hero.byte371 = static_cast<std::uint8_t>(selected);
}

Core::Expected<void, std::string> StepTheBattleSkill(const Ui::GameUiContext& context)
{
    Kernel::ActorState& hero = context.world.Hero();
    if (!HasBattleRole(context.world, hero, false))
        return {};
    auto cost = SkillCost(context);
    if (!cost.HasValue())
        return Core::Unexpected(std::move(cost).Error());
    if (cost.Value() > hero.byte372)
        return {};
    if (context.input.IsDown(Input::Key::Shift))
    {
        if (hero.byte373 == 0xff)
            hero.byte373 = hero.skillIndex;
        hero.skillIndex = static_cast<std::uint8_t>(SkillIndex(context.world, context.random, hero.byte371));
    }
    else if (hero.byte373 != 0xff)
    {
        hero.skillIndex = hero.byte373;
        hero.byte373 = 0xff;
    }
    return {};
}

Core::Expected<void, std::string> StepTheBattleSkillChoice(const Ui::GameUiContext& context, CastleSiegeState& castle)
{
    Kernel::ActorState& hero = context.world.Hero();
    if (!HasBattleRole(context.world, hero, true))
        return {};
    const std::int32_t x = context.mouseX;
    const std::int32_t y = context.mouseY;
    if (!IsInside(x, y, Zone(castle, SiegeLayer::Skill, "barra", SiegeBarBox)) && context.world.GameUi().wheel == 0)
        return {};
    std::uint8_t& pressed = castle.siegeBattleUi.skillPressed;
    if (context.world.GameUi().wheel > 0 ||
        (IsInside(x, y, Zone(castle, SiegeLayer::Skill, "subir", SiegeUpBox)) && context.world.Mouse().leftHeld))
    {
        ConsumeLeft(context.world);
        pressed = 1;
    }
    if (context.world.GameUi().wheel < 0 ||
        (IsInside(x, y, Zone(castle, SiegeLayer::Skill, "bajar", SiegeDownBox)) && context.world.Mouse().leftHeld))
    {
        ConsumeLeft(context.world);
        pressed = 2;
    }
    if (context.world.GameUi().wheel == 0 && pressed == 0)
        return {};
    if (context.world.GameUi().wheel != 0)
        pressed = context.world.GameUi().wheel > 0 ? 1 : 2;
    const std::uint32_t original = hero.byte371;
    std::uint32_t candidate = original;
    if (pressed == 2)
    {
        do
        {
            ++candidate;
            if (SkillIndex(context.world, context.random, candidate) > 0 && SkillForPost(candidate, hero, false))
            {
                hero.byte371 = static_cast<std::uint8_t>(candidate);
                break;
            }
        } while (std::bit_cast<std::int32_t>(candidate) < 0x49);
    }
    else if (pressed == 1)
    {
        do
        {
            --candidate;
            if (SkillIndex(context.world, context.random, candidate) > 0 && SkillForPost(candidate, hero, false))
            {
                hero.byte371 = static_cast<std::uint8_t>(candidate);
                break;
            }
        } while (std::bit_cast<std::int32_t>(candidate) > 0x42);
    }
    context.world.GameUi().wheel = 0;
    return {};
}
} // namespace Client::CastleSiege
