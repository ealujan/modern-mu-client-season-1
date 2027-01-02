#include "CastleSiege/CastleBattleCommands.h"

#include "Actors/ActorName.h"
#include "Core/CStrings.h"
#include "Core/TextCodec.h"
#include "Kernel/ActorSearch.h"
#include "Kernel/ShownName.h"

#include "Core/Expected.h"
#include "Maps/MapId.h"
#include "Protocol/CastleSiege/CastleBattle.h"
#include "Actors/ActorEffectFlags.h"
#include "Kernel/ActorState.h"
#include "CastleSiege/CastleBattleActors.h"
#include "CastleSiege/CastleSiegeMap.h"
#include "CastleSiege/CastleWeaponEffects.h"
#include "Tables/Literals.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"
#include "Chat/GameMessages.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Crt/OriginalFormat.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Chat/ChatRuntime.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

namespace Client::CastleSiege
{
namespace
{
namespace Battle = Protocol::CastleSiege;

Core::Expected<std::string, std::string> Text(const CastleReceiveContext& context, std::size_t index)
{
    const auto text = Ui::TextAt(context.texts, index);
    if (!text)
        return Core::Unexpected("falta el texto " + std::to_string(index) + " de Text.bmd para la batalla");
    return std::string(Core::UpToNul(*text));
}

Core::Expected<std::string, std::string> Formatted(const CastleReceiveContext& context, std::size_t index,
                                                   std::span<const Crt::FormatArgument> arguments,
                                                   Crt::FormatFunction function = Crt::FormatFunction::Wsprintf)
{
    auto text = Text(context, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    return Crt::FormatOriginal(function, text.Value(), arguments, "la respuesta del asedio");
}

Core::Expected<void, std::string> CancelPopup(const CastleReceiveContext& context)
{
    return CastleUi::CancelPopup(context.world, context.send, context.answerThePanelDialog);
}

Core::Expected<void, std::string> Popup(const CastleReceiveContext& context, std::span<const std::string> lines,
                                        std::uint32_t duration, std::int32_t placed = 1,
                                        Ui::PanelDialogOwner owner = Ui::PanelDialogOwner::None)
{
    context.world.Panels().delegated.panelDialog.timerMs = duration;
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x6600d0: falta el medidor del diálogo de la batalla"));
    Chat::ChatMessages messages(context.world, context.chat, *context.measure,
                                [screen = context.screen] { return screen; });
    auto opened = Ui::PopUpThePanelDialog(
        context.world.Panels().delegated.panelDialog,
        {.lines = lines, .flags = Ui::PanelDialogTimed, .owner = owner, .placed = placed, .texts = context.texts},
        *context.measure, context.world.Hud().dcFont, messages, context.tick);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return {};
}

Core::Expected<void, std::string> CrownAccess(const Battle::CrownAccess& access, const CastleReceiveContext& context)
{
    const auto first = Kernel::ActorWithKey(context.world, access.firstKey);
    if (access.status > 2)
        return {};
    std::array<std::string, 2> lines;
    if (access.status < 2)
    {
        // 1484 and 1485 have a %s that the original gives nothing, reading the stack: MuRet names who holds the switch.
        const std::string firstShown =
            first < Kernel::SearchedActors
                ? Kernel::ShownName(context.world.Actors()[first].name, context.world.Encodings().server)
                : std::string{};
        const std::array<Crt::FormatArgument, 1> firstName{Crt::StringArgument{firstShown}};
        auto message = Formatted(context, access.status == 0 ? 1484 : 1485, firstName);
        if (!message.HasValue())
            return Core::Unexpected(std::move(message).Error());
        lines[0] = std::move(message).Value();
        return Popup(context, std::span(lines).first(1), 3000);
    }
    const auto second = Kernel::ActorWithKey(context.world, access.secondKey);
    const Core::TextEncoding server = context.world.Encodings().server;
    const std::string secondShown = Kernel::ShownName(context.world.Actors()[second].name, server);
    const std::array<Crt::FormatArgument, 1> secondName{Crt::StringArgument{secondShown}};
    auto message = Formatted(context, 1486, secondName);
    if (!message.HasValue())
        return Core::Unexpected(std::move(message).Error());
    lines[0] = std::move(message).Value();
    const std::string firstShown = Kernel::ShownName(context.world.Actors()[first].name, server);
    const std::array<Crt::FormatArgument, 1> firstName{Crt::StringArgument{firstShown}};
    message = Formatted(context, 1488, firstName);
    if (!message.HasValue())
        return Core::Unexpected(std::move(message).Error());
    lines[1] = std::move(message).Value();
    return Popup(context, lines, 3000);
}

Core::Expected<void, std::string> CrownRegistration(const Battle::CrownRegistration& crown,
                                                    const CastleReceiveContext& context)
{
    if (auto cancelled = CancelPopup(context); !cancelled.HasValue())
        return cancelled;
    if (crown.result > 4)
        return {};
    Core::Expected<std::string, std::string> line = std::string{};
    std::uint32_t duration = 3000;
    if (crown.result == 0 || crown.result == 2)
    {
        duration = crown.result == 0 ? 30000u - crown.elapsed : 3000u;
        // 0x6602a0 comes before sprintf; the timer change stays even if the source is missing.
        context.world.Panels().delegated.panelDialog.timerMs = duration;
        const std::size_t textIndex = crown.result == 0 ? 1489 : 1491;
        auto label = Text(context, textIndex);
        if (!label.HasValue())
            return Core::Unexpected(std::move(label).Error());
        const std::array<Crt::FormatArgument, 2> args{Crt::TextArgument{textIndex, label.Value()},
                                                      std::bit_cast<std::int32_t>(crown.elapsed / 1000u)};
        line = Formatted(context, 1980, args, Crt::FormatFunction::Sprintf);
        // A Text.bmd without 1980, like the one of the 1.02i server, would leave the window without a word: the notice
        // goes alone.
        if (line.HasValue() && line.Value().empty())
            line = std::move(label);
    }
    else
        line = Text(context, crown.result == 1 ? 1490 : crown.result == 3 ? 1492 : 1982);
    if (!line.HasValue())
        return Core::Unexpected(std::move(line).Error());
    const std::array<std::string, 1> lines{std::move(line).Value()};
    return Popup(context, lines, duration, crown.result == 0 ? 0 : 1,
                 crown.result == 0 ? Ui::PanelDialogOwner::CastleCrownRegistration : Ui::PanelDialogOwner::None);
}

Core::Expected<void, std::string> CrownState(const Battle::CrownState& state, const CastleReceiveContext& context)
{
    if (auto cancelled = CancelPopup(context); !cancelled.HasValue())
        return cancelled;
    if (state.result > 2)
        return {};
    auto text = Text(context, std::size_t{1493} + state.result);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    const std::array<std::string, 1> lines{std::move(text).Value()};
    if (auto opened = Popup(context, lines, 3000); !opened.HasValue())
        return opened;
    if (state.result == 2)
        return {};
    // 0x511110: the first live one with +0x376 at 0xd8, or 400.
    std::size_t actor = 0;
    for (; actor < CastleBattleActorCount; ++actor)
        if (context.world.Actors()[actor].alive && context.world.Actors()[actor].word376 == 0xd8)
            break;
    context.world.Actors()[actor].flags78 = state.result == 0 ? 0x20000u : 0u;
    return {};
}

Core::Expected<void, std::string> CastleOwner(const Battle::CastleOwner& owner, const CastleReceiveContext& context)
{
    if (owner.result > 1)
        return {};
    std::string guild;
    for (const std::uint8_t byte : owner.guild)
    {
        if (byte == 0)
            break;
        guild.push_back(static_cast<char>(byte));
    }
    if (owner.result == 1)
        if (auto applied = ApplyTheCastleOwner(guild, context.world); !applied.HasValue())
            return applied;
    const std::string shown = Kernel::ShownName(guild, context.world.Encodings().server);
    const std::array<Crt::FormatArgument, 1> args{Crt::StringArgument{shown}};
    auto message = Formatted(context, std::size_t{1496} + owner.result, args);
    if (!message.HasValue())
        return Core::Unexpected(std::move(message).Error());
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x554610: falta el medidor del anuncio del castillo"));
    Ui::AddNotice(context.chat.area, *context.measure, context.world.Hud().dcFont, message.Value(), 1);
    return {};
}

Core::Expected<void, std::string> WeaponFailure(const CastleReceiveContext& context, bool firing)
{
    // 0x6c8618 and 0x6c862c: the original's EUC-KR literals, not Text.bmd indices.
    const auto literal = firing ? Tables::Literal::SiegeWeaponFireFailed : Tables::Literal::SiegeWeaponSelectFailed;
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x555190: falta el medidor del error del arma del castillo"));
    return Chat::AddGameMessage(context.world, context.chat, *context.measure, context.screen, {},
                                Tables::Shown(context.texts, literal), Ui::SystemMessage);
}

void SiegeSide(const Battle::SiegeSide& side, Kernel::ActorState& hero, Maps::MapId map)
{
    constexpr std::array<std::uint32_t, 5> Flags{0, 0x40000, 0x80000, 0x400000, 0x800000};
    if (side.side >= Flags.size())
        return;
    const auto flag = Flags[side.side];
    Actors::ApplyCastleSiegeFlags(hero, flag, map);
    if (side.side == 0)
        return;
    if (side.side == 1)
    {
        for (const std::uint32_t other : {0x80000u, 0x400000u, 0x800000u})
            if ((hero.flags78 & other) != 0)
            {
                hero.flags78 &= ~other;
                break;
            }
    }
    else
        hero.flags78 &= ~0x40000u;
    hero.flags78 |= flag;
}

Core::Expected<void, std::string> OpenTheGatePanel(const Battle::GateOpen& received,
                                                   const CastleReceiveContext& context)
{
    if (received.result != 1)
        return {};
    Ui::PanelRegistry panels(context.world, context.random);
    auto opened = panels.Open(Ui::SiegeGatePanel, received.key);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return {};
}

// 0x44f7b0 for the GateCommand: with result 1, the gate (+0x376 at 0x115) found by its key opens or closes.
template <typename Received>
Core::Expected<void, std::string> ApplyTheGate(const Received& received, const CastleReceiveContext& context)
{
    auto& world = context.world;
    if constexpr (std::is_same_v<Received, Battle::GateCommand>)
        if (received.result != 1)
            return {};
    const auto index = Kernel::ActorWithKey(world, received.key);
    auto& actor = world.Actors()[index];
    if constexpr (std::is_same_v<Received, Battle::GateCommand>)
    {
        if (actor.word376 != 0x115)
            return {};
    }
    else if (received.open != 0 && world.SelectedTargets()[2] == static_cast<std::int32_t>(index) &&
             world.SelectedTargets()[4] != -1)
        world.SelectedTargets()[4] = -1;
    if (context.entryResources == nullptr)
        return Core::Unexpected(std::string("0x44f340/0x44f560: faltan los recursos de la puerta"));
    return SetTheCastleGate(actor, actor, received.open != 0, *context.entryResources);
}

Core::Expected<void, std::string> OpenTheWeapon(const Battle::WeaponOpen& received, const CastleReceiveContext& context)
{
    if (received.result == 1)
        return ApplySiegeWeaponOpen(context, received.key, received.mode);
    if (received.result == 0)
        return WeaponFailure(context, false);
    return {};
}

Core::Expected<void, std::string> FireTheWeapon(const Battle::WeaponFire& received, const CastleReceiveContext& context)
{
    if (received.mode == 0)
        return WeaponFailure(context, true);
    if (context.entryResources == nullptr)
        return Core::Unexpected(std::string("0x44eea0: faltan los recursos del disparo del castillo"));
    return ApplyTheSiegeWeaponFire(received.key, received.kind, received.mode, received.x, received.y,
                                   *context.entryResources);
}
} // namespace

Core::Expected<void, std::string> ApplyCastleBattleCommand(const Battle::CastleBattlePacket& packet,
                                                           const CastleReceiveContext& context)
{
    auto& world = context.world;
    return std::visit(
        [&](const auto& received) -> Core::Expected<void, std::string>
        {
            using Received = std::decay_t<decltype(received)>;
            if constexpr (std::is_same_v<Received, Battle::GateOpen>)
                return OpenTheGatePanel(received, context);
            else if constexpr (std::is_same_v<Received, Battle::GateCommand> ||
                               std::is_same_v<Received, Battle::GateState>)
                return ApplyTheGate(received, context);
            else if constexpr (std::is_same_v<Received, Battle::CrownAccess>)
                return CrownAccess(received, context);
            else if constexpr (std::is_same_v<Received, Battle::CrownRegistration>)
                return CrownRegistration(received, context);
            else if constexpr (std::is_same_v<Received, Battle::CrownState>)
                return CrownState(received, context);
            else if constexpr (std::is_same_v<Received, Battle::SiegeActivation>)
            {
                auto loaded = SetTheSiegeActive(received.active, world, context.terrain, context.dataRoot);
                ResetSiegeClock(context.castle);
                return loaded;
            }
            else if constexpr (std::is_same_v<Received, Battle::CastleOwner>)
                return CastleOwner(received, context);
            else if constexpr (std::is_same_v<Received, Battle::SiegeSide>)
            {
                SiegeSide(received, world.Hero(), world.CurrentMap());
                return {};
            }
            else if constexpr (std::is_same_v<Received, Battle::PanelStatus>)
            {
                ReceiveSiegePanelStatus(context.castle, received.bytes, context.log);
                return {};
            }
            else if constexpr (std::is_same_v<Received, Battle::SiegeTime>)
            {
                SetSiegeClock(context.castle, received.hours, received.minutes, context.tick);
                return {};
            }
            else if constexpr (std::is_same_v<Received, Battle::WeaponOpen>)
                return OpenTheWeapon(received, context);
            else if constexpr (std::is_same_v<Received, Battle::WeaponFire>)
                return FireTheWeapon(received, context);
            else if constexpr (std::is_same_v<Received, Battle::WeaponImpact>)
            {
                if (context.entryResources == nullptr)
                    return Core::Unexpected(std::string("0x44efc0: faltan los recursos del impacto del castillo"));
                return ApplyTheSiegeWeaponImpact(received.kind, received.x, received.y, *context.entryResources);
            }
            else
                return Core::Unexpected(std::string("el paquete no es una orden B2 de la batalla"));
        },
        packet);
}
} // namespace Client::CastleSiege
