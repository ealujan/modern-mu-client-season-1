#include "CastleSiege/In/CastleSiegeReceive.h"

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Crt/Msvc6Sort.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Kernel/ActorState.h"
#include "Chat/GameMessages.h"
#include "CastleSiege/SiegeBattleUi.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "CastleSiege/CastleWindows.h"
#include "Kernel/WorldRuntime.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/WorldState.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/PanelRegistry.h"
#include "Ui/OldControls.h"
#include "Tables/SkillId.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Client::CastleSiege::In
{
namespace
{
namespace Castle = Protocol::CastleSiege;

// The Text.bmd texts the cases show (0x76bd1dc + id × 300).
constexpr std::size_t Text860 = 860;   // 0x76fc1ac
constexpr std::size_t Text1386 = 1386; // 0x7722a14
constexpr std::size_t Text1609 = 1609; // 0x7732f68
constexpr std::size_t Text1616 = 1616; // 0x773379c

// 0x4df806: the life of the record B2 05 builds.
constexpr std::uint32_t BoughtGateLife = 500000;
constexpr std::uint32_t BoughtStatueLife = 400000;
constexpr std::uint8_t NoSavedSkill = Tables::NoSkill;

std::string_view CString(std::string_view text)
{
    const std::size_t end = text.find('\0');
    return end == std::string_view::npos ? text : text.substr(0, end);
}

// 0x555190(name, text, 1). The name is an empty string of the .bss (0x5767ab0..0x5767b48, which are only pushed).
Core::Expected<void, std::string> ShowMessage(const CastleReceiveContext& context, std::size_t index)
{
    if (context.measure == nullptr)
    {
        return Core::Unexpected(std::string("0x555190: no hay con qué medir el mensaje"));
    }
    const std::optional<std::string_view> text = Ui::TextAt(context.texts, index);
    if (!text)
    {
        return Core::Unexpected("el texto " + std::to_string(index) + " de Text.bmd no está");
    }
    return Chat::AddGameMessage(context.world.Runtime(), *context.measure, context.screen, std::string_view{},
                                CString(*text), Ui::SystemMessage);
} // namespace Client::CastleSiege::In

CastleSiege::CastleSiegeState& CastleOf(const CastleReceiveContext& context)
{
    return context.world.Runtime().castleSiege;
}

// What falls outside 0x7d5c504..0x7d5c658: the original writes anyway (Q-C1360); MuRet discards the whole packet.
Core::Expected<void, std::string> Discard(const CastleReceiveContext& context, std::string_view what,
                                          std::uint32_t address)
{
    context.log.Warning("se descarta {}: el registro de {:#x} cae fuera de 0x7d5c504..0x7d5c658 (Q-C1360)", what,
                        address);
    return {};
}

// 0x668fd0: where it copies a whole record; std::nullopt for a type that is neither gate nor statue (copies nothing).
std::optional<std::uint32_t> RecordTarget(std::uint32_t type, std::uint32_t index)
{
    if (type != CastleSiege::GateType && type != CastleSiege::StatueType)
    {
        return std::nullopt;
    }
    return CastleSiege::NpcRecordAddress(type, index);
}

std::uint32_t RecordU32(const Castle::NpcRecord& record, std::size_t at)
{
    std::uint32_t value = 0;
    for (std::size_t i = 4; i-- > 0;)
    {
        value = (value << 8u) | std::to_integer<std::uint32_t>(record[at + i]);
    }
    return value;
}

// 0x668fd0 on several records: checks them all before copying the first.
Core::Expected<void, std::string> StoreTheNpcRecords(const CastleReceiveContext& context, std::string_view what,
                                                     const std::vector<Castle::NpcRecord>& records)
{
    for (const Castle::NpcRecord& record : records)
    {
        const auto target =
            RecordTarget(RecordU32(record, CastleSiege::RecordType), RecordU32(record, CastleSiege::RecordIndex));
        if (target && !CastleSiege::CastleData::Holds(*target, CastleSiege::NpcRecordBytes))
        {
            return Discard(context, what, *target);
        }
    }
    for (const Castle::NpcRecord& record : records)
    {
        const auto target =
            RecordTarget(RecordU32(record, CastleSiege::RecordType), RecordU32(record, CastleSiege::RecordIndex));
        if (!target)
        {
            continue;
        }
        std::array<std::uint8_t, CastleSiege::NpcRecordBytes> bytes{};
        std::ranges::transform(record, bytes.begin(), [](std::byte b) { return std::to_integer<std::uint8_t>(b); });
        CastleOf(context).data.SetBytes(*target, bytes);
    }
    return {};
}

void PutU32(Castle::NpcRecord& record, std::size_t at, std::uint32_t value)
{
    for (std::size_t i = 0; i < 4; ++i)
    {
        record[at + i] = static_cast<std::byte>(value >> (8u * i));
    }
}

// B2 00, 0x4e50bd (tabla 0x4e61c4).
Core::Expected<void, std::string> ApplyState(const Castle::CastleState& state, const CastleReceiveContext& context)
{
    switch (state.result)
    {
    case 0:
        return ShowMessage(context, 1500);
    case 1:
    case 2:
    {
        // 0x4e50f2: 0x6599a0(0x80000, 0) without checking what it returns, and 0x64b0f0.
        Ui::PanelRegistry panels(context.world, context.random);
        auto opened = panels.Open(Ui::CastleSiegePanel);
        if (!opened.HasValue())
        {
            return Core::Unexpected(std::move(opened).Error());
        }
        StoreTheCastleState(state, context.world.Runtime());
        return {};
    }
    case 3:
        return ShowMessage(context, 1501);
    case 4:
        return ShowMessage(context, 1502);
    default:
        return {};
    }
}

// B2 01, 0x4df080 (table 0x4df170): one message per result, from 1503 to 1511; with 1, before, 0x64d290(1).
Core::Expected<void, std::string> ApplyRegister(const Castle::RegisterResult& result,
                                                const CastleReceiveContext& context)
{
    constexpr std::uint8_t LastResult = 8;
    if (result.result > LastResult)
    {
        return {};
    }
    if (result.result == Castle::ResultOk)
    {
        CastleOf(context).registration.registered = 1;
    }
    return ShowMessage(context, 1503 + std::size_t{result.result});
}

// B2 02, 0x4df1a0 (tabla 0x4df6ac).
Core::Expected<void, std::string> ApplyGiveUp(const Castle::GiveUpResult& result, const CastleReceiveContext& context)
{
    switch (result.result)
    {
    case 0:
        return ShowMessage(context, 1512);
    case 1:
        // 0x4df1e7..0x4df660: C1 04 B2 03 and C1 03 B4 through the game socket, 0x64d290(0) and the message.
        if (!context.send)
        {
            return Core::Unexpected(std::string("0x4df1e7: el B2 02 con 1 manda dos paquetes y no hay GameServer"));
        }
        context.send(Castle::WriteRegistrationRequest());
        context.send(Castle::WriteSiegeGuildListRequest());
        CastleOf(context).registration.registered = 0;
        return ShowMessage(context, 1513);
    case 2:
        return ShowMessage(context, 1514);
    case 3:
        return ShowMessage(context, 1515);
    default:
        return {};
    }
}

// B2 03, 0x4e5186: with 0 or 2, 0x64d290(0); with 1, 0x64d290(pkt[0x11] == 0) and 0x64d2b0 with the marks.
void ApplyRegistration(const Castle::RegistrationInfo& info, CastleSiege::SiegeRegistrationWindow& window)
{
    if (info.result == 0 || info.result == 2)
    {
        window.registered = 0;
    }
    else if (info.result == Castle::ResultOk)
    {
        window.registered = info.gaveUp == 0 ? 1u : 0u;
        window.marks = info.marks;
    }
}

// B2 04, 0x4e51fa (tabla 0x4e61d8).
Core::Expected<void, std::string> ApplyRegisterMark(const Castle::RegisterMarkResult& result,
                                                    const CastleReceiveContext& context)
{
    switch (result.result)
    {
    case 0:
        return ShowMessage(context, 1516);
    case 1:
        // 0x64d2b0, without a message.
        CastleOf(context).registration.marks = result.marks;
        return {};
    case 2:
        return ShowMessage(context, 1517);
    case 3:
        return ShowMessage(context, 1518);
    default:
        return {};
    }
}

// B2 05, 0x4df7d0 (tabla 0x4df890).
Core::Expected<void, std::string> ApplyNpcBuy(const Castle::NpcBuyResult& result, const CastleReceiveContext& context)
{
    switch (result.result)
    {
    case 0:
        return ShowMessage(context, 1519);
    case 1:
    {
        // 0x4df806: the record on the stack, with defense and recovery at 0, both lives and +0x1a at 1. +0x18, +0x19
        // and +0x1b keep whatever was on the stack (Q-C1361): MuRet, 0.
        Castle::NpcRecord record{};
        const std::uint32_t life = result.type == CastleSiege::GateType ? BoughtGateLife : BoughtStatueLife;
        PutU32(record, CastleSiege::RecordType, result.type);
        PutU32(record, CastleSiege::RecordIndex, result.index);
        PutU32(record, CastleSiege::RecordMaxLife, life);
        PutU32(record, CastleSiege::RecordLife, life);
        record[CastleSiege::RecordAlive] = std::byte{1};
        return StoreTheNpcRecords(context, "el B2 05", std::vector<Castle::NpcRecord>{record});
    }
    case 2:
        return ShowMessage(context, Text1386);
    case 3:
        return ShowMessage(context, 1520);
    case 4:
        return ShowMessage(context, Text1616);
    default:
        return {};
    }
}

// B2 06, 0x4e52b7 (table 0x4e61e8): with 1, 0x669030 and the two lives, crossed.
Core::Expected<void, std::string> ApplyNpcRepair(const Castle::NpcRepairResult& result,
                                                 const CastleReceiveContext& context)
{
    switch (result.result)
    {
    case 0:
        return ShowMessage(context, 1519);
    case 1:
    {
        const std::uint32_t record = CastleSiege::NpcRecordAddress(result.type, result.index);
        if (!CastleSiege::CastleData::Holds(record + CastleSiege::RecordMaxLife, 8))
        {
            return Discard(context, "el B2 06", record);
        }
        CastleOf(context).data.SetU32(record + CastleSiege::RecordLife, result.life);
        CastleOf(context).data.SetU32(record + CastleSiege::RecordMaxLife, result.maxLife);
        return {};
    }
    case 2:
        return ShowMessage(context, Text1386);
    case 3:
        return ShowMessage(context, 1520);
    default:
        return {};
    }
}

// B2 07, 0x4df950 (table 0x4dfa64): with 1, 0x669030 and what goes up (1 defense, 2 recovery, 3 both lives).
Core::Expected<void, std::string> ApplyNpcUpgrade(const Castle::NpcUpgradeResult& result,
                                                  const CastleReceiveContext& context)
{
    constexpr std::uint8_t LastResult = 7;
    if (result.result == 0)
    {
        return ShowMessage(context, 1519);
    }
    if (result.result == 2)
    {
        return ShowMessage(context, Text1386);
    }
    if (result.result >= 3 && result.result <= LastResult)
    {
        return ShowMessage(context, 1520 + std::size_t{result.result} - 3);
    }
    if (result.result != Castle::ResultOk)
    {
        return {};
    }
    const std::uint32_t record = CastleSiege::NpcRecordAddress(result.type, result.index);
    std::uint32_t at = 0;
    std::uint32_t size = 4;
    switch (result.kind)
    {
    case 1:
        at = CastleSiege::RecordDefense;
        break;
    case 2:
        at = CastleSiege::RecordRecovery;
        break;
    case 3:
        at = CastleSiege::RecordMaxLife;
        size = 8;
        break;
    default:
        return {};
    }
    if (!CastleSiege::CastleData::Holds(record + at, size))
    {
        return Discard(context, "el B2 07", record);
    }
    CastleOf(context).data.SetU32(record + at, result.value);
    if (result.kind == 3)
    {
        CastleOf(context).data.SetU32(record + CastleSiege::RecordLife, result.value);
    }
    return {};
}

// B2 08, 0x4e537b: with 1, 0x669070.
Core::Expected<void, std::string> ApplyTaxInfo(const Castle::TaxInfo& info, const CastleReceiveContext& context)
{
    switch (info.result)
    {
    case 0:
        return ShowMessage(context, 1525);
    case 1:
    {
        CastleSiege::CastleData& data = CastleOf(context).data;
        data.SetU32(CastleSiege::ServerChaosTaxAt, info.chaosTax);
        data.SetU32(CastleSiege::ChaosTaxAt, info.chaosTax);
        data.SetU32(CastleSiege::ServerStoreTaxAt, info.storeTax);
        data.SetU32(CastleSiege::StoreTaxAt, info.storeTax);
        data.SetU64(CastleSiege::CastleMoneyAt, info.money);
        return {};
    }
    case 2:
        return ShowMessage(context, Text1386);
    default:
        return {};
    }
}

// B2 09, 0x4e53e7: with 1, the hunting zone's price ([0x7d53700] + 0x18) or 0x6690f0.
Core::Expected<void, std::string> ApplyTaxRate(const Castle::TaxRateResult& rate, const CastleReceiveContext& context)
{
    switch (rate.result)
    {
    case 0:
        return ShowMessage(context, 1526);
    case 1:
    {
        CastleSiege::CastleSiegeState& castle = CastleOf(context);
        if (rate.kind == 3)
        {
            castle.huntZone.fee = rate.value;
        }
        else if (rate.kind == 1)
        {
            castle.data.SetU32(CastleSiege::ServerChaosTaxAt, rate.value);
            castle.data.SetU32(CastleSiege::ChaosTaxAt, rate.value);
        }
        else if (rate.kind == 2)
        {
            castle.data.SetU32(CastleSiege::ServerStoreTaxAt, rate.value);
            castle.data.SetU32(CastleSiege::StoreTaxAt, rate.value);
        }
        return {};
    }
    case 2:
        return ShowMessage(context, Text1386);
    default:
        return {};
    }
}

// B2 10, 0x4e548a: with 1, 0x669160.
Core::Expected<void, std::string> ApplyMoneyOut(const Castle::MoneyOutResult& out, const CastleReceiveContext& context)
{
    switch (out.result)
    {
    case 0:
        return ShowMessage(context, 1527);
    case 1:
        CastleOf(context).data.SetU64(CastleSiege::CastleMoneyAt, out.money);
        return {};
    case 2:
        return ShowMessage(context, Text1386);
    default:
        return {};
    }
}

// B2 1A, 0x4e54f6.
void ApplySiegeFlags(const Castle::SiegeFlags& flags, Kernel::WorldRuntime& runtime)
{
    if (flags.which == 1)
    {
        runtime.castleSiege.taxes.chaosBox = flags.value;
    }
    else if (flags.which == 2)
    {
        runtime.castleSiege.taxes.shop = flags.value;
    }
}

// B2 1F, 0x4e5532.
Core::Expected<void, std::string> ApplyHuntZoneGate(const Castle::HuntZoneGateResult& gate,
                                                    const CastleReceiveContext& context)
{
    switch (gate.result)
    {
    case 0:
        return CastleUi::FailurePopup(context, 0x76fc1ac);
    case 1:
        CastleOf(context).huntZone.allowed = gate.allowed != 0 ? 1 : 0;
        return {};
    case 2:
        return CastleUi::FailurePopup(context, 0x7722a14);
    default:
        return {};
    }
}

// B3, 0x4dfc60.
Core::Expected<void, std::string> ApplyNpcList(const Castle::NpcList& list, const CastleReceiveContext& context)
{
    switch (list.result)
    {
    case 0:
        return ShowMessage(context, Text860);
    case 1:
        return StoreTheNpcRecords(context, "el B3", list.records);
    case 2:
        return ShowMessage(context, Text1386);
    default:
        return {};
    }
}

// The lists' vtable + 0x2c: 0x484670 for the siege guilds and 0x485d60 for the registered ones.
void ClearGuildList(Ui::OldList& list, std::deque<CastleSiege::CastleGuildRow>& rows)
{
    rows.clear();
    Ui::SelectInTheList(list, 0, 0);
    list.scroll = 0;
}

void AppendGuild(Ui::OldList& list, std::deque<CastleSiege::CastleGuildRow>& rows, const Castle::GuildName& name,
                 std::uint32_t marks, std::uint8_t first, std::uint8_t second)
{
    if (name[0] == std::byte{0})
        return;
    CastleSiege::CastleGuildRow row{.marks = marks, .first = first, .second = second};
    bool ended = false;
    for (std::size_t i = 0; i < name.size(); ++i)
    {
        ended = ended || name[i] == std::byte{0};
        row.name[i] = ended ? '\0' : static_cast<char>(std::to_integer<std::uint8_t>(name[i]));
    }
    rows.push_front(row);
    // 0x46f7e0/0x470bb0: v6c trims the BACK before sorting, and the selected one ends at count.
    while (rows.size() > static_cast<std::size_t>(list.maxEntries))
        rows.pop_back();
    Ui::SelectInTheList(list, rows.size(), static_cast<std::int32_t>(rows.size()));
    Ui::ScrollTheList(list, rows.size(), -10000);
}

// B4, 0x4dfce0.
Core::Expected<void, std::string> ApplySiegeGuildList(const Castle::SiegeGuildList& list,
                                                      const CastleReceiveContext& context)
{
    if (list.result == 0)
    {
        return ShowMessage(context, Text860);
    }
    if (list.result == Castle::ResultOk)
    {
        auto& window = CastleOf(context).registration;
        // 0x64d2f0.
        ClearGuildList(window.siegeGuildList, window.siegeGuilds);
        for (const auto& entry : list.entries)
            AppendGuild(window.siegeGuildList, window.siegeGuilds, entry.name, entry.marks, entry.first, entry.second);
        // 0x64d300 → 0x46f940 → 0x48d710 (MSVC6's _Sort), with 0x46f920.
        Crt::Msvc6Sort(window.siegeGuilds,
                       [](const CastleSiege::CastleGuildRow& left, const CastleSiege::CastleGuildRow& right)
                       { return std::bit_cast<std::int32_t>(left.marks) < std::bit_cast<std::int32_t>(right.marks); });
        return {};
    }
    return {};
}

// B5, 0x4dfd80 (tabla 0x4dfe24).
Core::Expected<void, std::string> ApplyRegisteredGuildList(const Castle::RegisteredGuildList& list,
                                                           const CastleReceiveContext& context)
{
    switch (list.result)
    {
    case 0:
        return ShowMessage(context, Text860);
    case 1:
    {
        auto& window = CastleOf(context).registration;
        // 0x64d340.
        ClearGuildList(window.registeredGuildList, window.registeredGuilds);
        for (const auto& entry : list.entries)
            AppendGuild(window.registeredGuildList, window.registeredGuilds, entry.name, 0, entry.first, entry.second);
        return {};
    }
    case 2:
    case 3:
        return ShowMessage(context, Text1609);
    default:
        return {};
    }
}

// B6, 0x4e0ed0: only with the class 2 siege panel ([0x5763530], the first method).
Core::Expected<void, std::string> ApplyMinimapPoints(const Castle::MinimapPoints& points,
                                                     const CastleReceiveContext& context)
{
    constexpr std::uint8_t MinimapPanelKind = 2;
    if (context.world.Runtime().castleSiege.siegePanelKind != MinimapPanelKind)
    {
        return {};
    }
    // 0x411e80: clears the vector before the loop, even without points; +0x20 goes back to 1.
    auto& runtime = context.world.Runtime();
    runtime.castleSiege.siegePanel.members.clear();
    runtime.castleSiege.siegePanel.membersHidden = 1;
    for (const auto& point : points.points)
        AppendSiegePanelMember(runtime, 0, point.x, point.y);
    return {};
}

// B8 01, 0x4e0700 on the hero ([0x743a170]).
void ApplyKillCount(const Castle::KillCount& count, Kernel::WorldState& world)
{
    Kernel::ActorState& hero = world.Hero();
    if (count.value != 0)
    {
        hero.byte372 = count.value;
        return;
    }
    if (hero.byte373 != NoSavedSkill)
    {
        hero.skillIndex = hero.byte373;
    }
    hero.byte373 = NoSavedSkill;
    hero.byte372 = 0;
}

// strncpy(destination, source, n): up to the first 0, and the rest at 0.
template <std::size_t Size, std::size_t Out>
void StrNCopy(const std::array<std::byte, Size>& from, std::array<std::uint8_t, Out>& to)
{
    static_assert(Size <= Out);
    bool ended = false;
    for (std::size_t i = 0; i < Size; ++i)
    {
        ended = ended || from[i] == std::byte{0};
        to[i] = ended ? std::uint8_t{0} : std::to_integer<std::uint8_t>(from[i]);
    }
}
} // namespace

void StoreTheCastleState(const Protocol::CastleSiege::CastleState& state, Kernel::WorldRuntime& runtime)
{
    CastleSiege::SiegeRegistrationWindow& window = runtime.castleSiege.registration;
    runtime.panels.delegated.castleSiege = 1;
    window.state = state.state;
    StrNCopy(state.ownerGuild, window.ownerGuild);
    StrNCopy(state.ownerMaster, window.ownerMaster);
    for (std::size_t i = 0; i < window.dates.size(); ++i)
    {
        window.dates[i] = CastleSiege::SiegeDate{.year = state.dates[i].year, .rest = state.dates[i].rest};
    }
    window.remaining = state.remaining;
}

Core::Expected<void, std::string> ApplyCastleSiegePacket(const Protocol::CastleSiege::CastleSiegePacket& packet,
                                                         const CastleReceiveContext& context)
{
    return std::visit(
        [&context](const auto& received) -> Core::Expected<void, std::string>
        {
            using Received = std::decay_t<decltype(received)>;
            if constexpr (std::is_same_v<Received, Castle::CastleState>)
                return ApplyState(received, context);
            else if constexpr (std::is_same_v<Received, Castle::RegisterResult>)
                return ApplyRegister(received, context);
            else if constexpr (std::is_same_v<Received, Castle::GiveUpResult>)
                return ApplyGiveUp(received, context);
            else if constexpr (std::is_same_v<Received, Castle::RegistrationInfo>)
            {
                ApplyRegistration(received, CastleOf(context).registration);
                return {};
            }
            else if constexpr (std::is_same_v<Received, Castle::RegisterMarkResult>)
                return ApplyRegisterMark(received, context);
            else if constexpr (std::is_same_v<Received, Castle::NpcBuyResult>)
                return ApplyNpcBuy(received, context);
            else if constexpr (std::is_same_v<Received, Castle::NpcRepairResult>)
                return ApplyNpcRepair(received, context);
            else if constexpr (std::is_same_v<Received, Castle::NpcUpgradeResult>)
                return ApplyNpcUpgrade(received, context);
            else if constexpr (std::is_same_v<Received, Castle::TaxInfo>)
                return ApplyTaxInfo(received, context);
            else if constexpr (std::is_same_v<Received, Castle::TaxRateResult>)
                return ApplyTaxRate(received, context);
            else if constexpr (std::is_same_v<Received, Castle::MoneyOutResult>)
                return ApplyMoneyOut(received, context);
            else if constexpr (std::is_same_v<Received, Castle::SiegeFlags>)
            {
                ApplySiegeFlags(received, context.world.Runtime());
                return {};
            }
            else if constexpr (std::is_same_v<Received, Castle::HuntZoneGateResult>)
                return ApplyHuntZoneGate(received, context);
            else if constexpr (std::is_same_v<Received, Castle::NpcList>)
                return ApplyNpcList(received, context);
            else if constexpr (std::is_same_v<Received, Castle::SiegeGuildList>)
                return ApplySiegeGuildList(received, context);
            else if constexpr (std::is_same_v<Received, Castle::RegisteredGuildList>)
                return ApplyRegisteredGuildList(received, context);
            else if constexpr (std::is_same_v<Received, Castle::MinimapPoints>)
                return ApplyMinimapPoints(received, context);
            else
            {
                static_assert(std::is_same_v<Received, Castle::KillCount>);
                ApplyKillCount(received, context.world);
                return {};
            }
        },
        packet);
}
} // namespace Client::CastleSiege::In
