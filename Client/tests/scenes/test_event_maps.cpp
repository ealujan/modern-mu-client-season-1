#include "CastleSiege/CastleSiegeState.h"
#include "Protocol/CastleSiege/CastleBattle.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Kernel/ActorState.h"
#include "support/Packets.h"
#include "Events/EventMapObject.h"
#include "Events/EventsState.h"
#include "Kernel/CrywolfGlobals.h"
#include "Kernel/GuildBattle.h"
#include "Maps/MapId.h"
#include "Kernel/WorldState.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelRegistry.h"
#include "support/EventMaps.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
class MapScene : public GuiScene
{
public:
    explicit MapScene(EntryMap map) : m_map(map) {}

protected:
    std::optional<EntryMap> StartsIn() const override
    {
        return m_map;
    }

private:
    EntryMap m_map;
};

struct MapCase
{
    std::uint8_t map = 0;
    std::optional<Events::EventMapKind> event;
};

class EventMapsTest : public MapScene, public ::testing::WithParamInterface<MapCase>
{
public:
    EventMapsTest() : MapScene({.map = GetParam().map}) {}
};

TEST_P(EventMapsTest, TheSceneStartsInTheMapItNames)
{
    EXPECT_EQ(Maps::Number(World().CurrentMap()), GetParam().map);
    const std::optional<Events::EventMapObject>& object = m_world->States().events.eventObject;
    const std::optional<Events::EventMapKind> kind =
        object ? std::optional{object->kind} : std::optional<Events::EventMapKind>{};
    EXPECT_EQ(kind, GetParam().event);
}

INSTANTIATE_TEST_SUITE_P(Maps, EventMapsTest,
                         ::testing::Values(MapCase{9, Events::EventMapKind::DevilSquare},
                                           MapCase{11, Events::EventMapKind::BloodCastle},
                                           MapCase{18, Events::EventMapKind::ChaosCastle}, MapCase{30, std::nullopt},
                                           MapCase{34, std::nullopt}),
                         [](const auto& row) { return "Map" + std::to_string(row.param.map); });

// The header's type, the opcode behind it and the size it declares.
void ExpectTheHeader(const std::vector<std::byte>& bytes, std::uint8_t type, std::uint8_t opcode)
{
    const std::size_t head = type == 0xc1 ? 2 : 3;
    const std::size_t size =
        type == 0xc1 ? std::to_integer<std::size_t>(bytes[1])
                     : (std::to_integer<std::size_t>(bytes[1]) << 8u) | std::to_integer<std::size_t>(bytes[2]);
    EXPECT_EQ(std::to_integer<std::uint8_t>(bytes[0]), type);
    EXPECT_EQ(std::to_integer<std::uint8_t>(bytes[head]), opcode);
    EXPECT_EQ(size, bytes.size());
}

Protocol::CastleSiege::CastleSiegePacket SiegeRead(std::vector<std::byte> bytes)
{
    auto read = Protocol::CastleSiege::ReadCastleSiegePacket(PacketOf(std::move(bytes)));
    EXPECT_TRUE(read.HasValue());
    return read.HasValue() ? std::move(read).Value() : Protocol::CastleSiege::CastleSiegePacket{};
}

class CastleMapTest : public MapScene
{
public:
    CastleMapTest() : MapScene({.map = 30}) {}

protected:
    bool HidesTheSiegePanel() const override
    {
        return false;
    }
};

TEST_F(CastleMapTest, TheSiegePanelStaysWhenTheSceneKeepsIt)
{
    const CastleSiege::CastleSiegeState& castle = m_world->States().castleSiege;
    EXPECT_EQ(castle.siegePanelKind, std::uint8_t{0});
    EXPECT_EQ(castle.siegePanel.visible, 1);
    Run("frame");
}

// Blood Castle has the event object that 92 and 9B write.
class EventPacketsTest : public MapScene
{
public:
    EventPacketsTest() : MapScene({.map = 11}) {}
};

struct PacketCase
{
    std::string_view name;
    std::vector<std::byte> packet;
    std::function<bool()> written;
};

// Each builder with the client's own reader: the header, the size it declares and every field in its byte order.
TEST(EventMapsPackets, TheClientsReaderReadsTheNpcList)
{
    namespace Castle = Protocol::CastleSiege;
    constexpr std::array<Packets::NpcRecordFields, 2> Records{{{.type = 0x115,
                                                                .index = 1,
                                                                .defense = 2,
                                                                .recovery = 3,
                                                                .maxLife = 0x01020304,
                                                                .life = 0x0a0b0c0d,
                                                                .alive = 1},
                                                               {.type = 0x11b, .index = 4}}};

    ExpectTheHeader(Packets::NpcList(1, Records), 0xc2, 0xb3);
    EXPECT_EQ(Packets::NpcList(1, Records).size(), 0xcu + 2 * 0x1cu);
    const auto npcs = std::get<Castle::NpcList>(SiegeRead(Packets::NpcList(1, Records)));
    EXPECT_EQ(npcs.result, 1);
    ASSERT_EQ(npcs.records.size(), 2u);
    CastleSiege::CastleData data;
    std::array<std::uint8_t, CastleSiege::NpcRecordBytes> record{};
    std::ranges::transform(npcs.records[0], record.begin(),
                           [](std::byte byte) { return std::to_integer<std::uint8_t>(byte); });
    data.SetBytes(CastleSiege::CastleDataBase, record);
    const auto field = [&data](std::uint32_t at) { return data.U32(CastleSiege::CastleDataBase + at); };
    EXPECT_EQ(field(CastleSiege::RecordType), 0x115u);
    EXPECT_EQ(field(CastleSiege::RecordIndex), 1u);
    EXPECT_EQ(field(CastleSiege::RecordDefense), 2u);
    EXPECT_EQ(field(CastleSiege::RecordRecovery), 3u);
    EXPECT_EQ(field(CastleSiege::RecordMaxLife), 0x01020304u);
    EXPECT_EQ(field(CastleSiege::RecordLife), 0x0a0b0c0du);
    EXPECT_EQ(record[CastleSiege::RecordAlive], 1);
}

TEST(EventMapsPackets, TheClientsReaderReadsTheGuildLists)
{
    namespace Castle = Protocol::CastleSiege;
    constexpr std::array<Packets::SiegeGuildFields, 2> Siege{
        {{.name = "Talas", .marks = 0x01020304, .first = 1, .second = 2}, {.name = "Ocholetr", .marks = 7}}};
    constexpr std::array<Packets::RegisteredGuildFields, 1> Registered{{{.first = 1, .second = 2, .name = "Ceibos"}}};

    ExpectTheHeader(Packets::SiegeGuildList(1, Siege), 0xc2, 0xb4);
    EXPECT_EQ(Packets::SiegeGuildList(1, Siege).size(), 0xcu + 2 * 0xeu);
    const auto guilds = std::get<Castle::SiegeGuildList>(SiegeRead(Packets::SiegeGuildList(1, Siege)));
    ASSERT_EQ(guilds.entries.size(), 2u);
    EXPECT_EQ(guilds.entries[0].name[0], std::byte{'T'});
    EXPECT_EQ(guilds.entries[0].marks, 0x01020304u);
    EXPECT_EQ(guilds.entries[0].first, 1);
    EXPECT_EQ(guilds.entries[0].second, 2);
    EXPECT_EQ(guilds.entries[1].name[7], std::byte{'r'});
    EXPECT_EQ(guilds.entries[1].marks, 7u);

    ExpectTheHeader(Packets::RegisteredGuildList(1, Registered), 0xc2, 0xb5);
    EXPECT_EQ(Packets::RegisteredGuildList(1, Registered).size(), 0xcu + 10u);
    const auto registered =
        std::get<Castle::RegisteredGuildList>(SiegeRead(Packets::RegisteredGuildList(1, Registered)));
    ASSERT_EQ(registered.entries.size(), 1u);
    EXPECT_EQ(registered.entries[0].first, 1);
    EXPECT_EQ(registered.entries[0].second, 2);
    EXPECT_EQ(registered.entries[0].name[5], std::byte{'s'});
}

TEST(EventMapsPackets, TheClientsReadersReadTheMinimapAndTheKillCount)
{
    namespace Castle = Protocol::CastleSiege;
    constexpr std::array<Packets::MinimapPointFields, 2> Points{{{.x = 10, .y = 20}, {.x = 200, .y = 30}}};
    constexpr std::array<Packets::MinimapMemberFields, 2> Members{
        {{.index = 1, .x = 10, .y = 20}, {.index = 0xff, .x = 30, .y = 40}}};

    ExpectTheHeader(Packets::MinimapPoints(Points), 0xc2, 0xb6);
    EXPECT_EQ(Packets::MinimapPoints(Points).size(), 8u + 2 * 2u);
    const auto points = std::get<Castle::MinimapPoints>(SiegeRead(Packets::MinimapPoints(Points)));
    ASSERT_EQ(points.points.size(), 2u);
    EXPECT_EQ(points.points[1].x, 200);
    EXPECT_EQ(points.points[1].y, 30);

    ExpectTheHeader(Packets::MinimapMembers(Members), 0xc1, 0xbb);
    EXPECT_EQ(Packets::MinimapMembers(Members).size(), 5u + 2 * 3u);
    const auto battle = Castle::ReadCastleBattlePacket(PacketOf(Packets::MinimapMembers(Members)));
    ASSERT_TRUE(battle.HasValue());
    const auto& members = std::get<Castle::MinimapMembers>(battle.Value()).members;
    ASSERT_EQ(members.size(), 2u);
    EXPECT_EQ(members[1].index, 0xff);
    EXPECT_EQ(members[1].x, 30);
    EXPECT_EQ(members[1].y, 40);

    ExpectTheHeader(Packets::KillCount(9), 0xc1, 0xb8);
    EXPECT_EQ(Packets::KillCount(9).size(), 5u);
    EXPECT_EQ(std::get<Castle::KillCount>(SiegeRead(Packets::KillCount(9))).value, 9);
}

TEST_F(EventPacketsTest, EachPacketReachesItsHandler)
{
    const Events::EventsState& events = m_world->States().events;
    CastleSiege::CastleSiegeState& castle = m_world->States().castleSiege;
    // By hand: B6 and BB only reach a siege panel of class 2, which the castle's map builds.
    castle.siegePanelKind = std::uint8_t{2};
    constexpr std::array<Packets::NpcRecordFields, 1> Records{{{.type = 0x115, .index = 1, .life = 77}}};
    constexpr std::array<Packets::SiegeGuildFields, 1> Siege{{{.name = "Talas", .marks = 12}}};
    constexpr std::array<Packets::RegisteredGuildFields, 1> Registered{{{.name = "Ceibos"}}};
    constexpr std::array<Packets::MinimapPointFields, 1> Points{{{.x = 10, .y = 20}}};
    constexpr std::array<Packets::MinimapMemberFields, 1> Members{{{.index = 3, .x = 30, .y = 40}}};
    constexpr std::array<std::uint8_t, 6> Rates{11, 12, 13, 14, 15, 16};
    constexpr std::array<std::uint8_t, 2> Flags{1, 7};
    constexpr std::array<std::uint8_t, 9> Altars{0x78, 0x56, 0x34, 0x12, 1, 2, 3, 4, 5};
    const std::vector<PacketCase> cases{
        {"30", Packets::NpcTalk(3, Rates), [&] { return m_world->States().chaosMix.chaosRates[5] == 16; }},
        {"92", Packets::EventCountdown(2), [&] { return events.eventObject->field08 == 3; }},
        {"9B", Packets::EventPlayState(1, 300, 40, 5),
         [&]
         {
             const Events::EventMapObject& object = *events.eventObject;
             return object.field10 == 2 && object.field14[1] == 300 && object.field14[2] == 40 &&
                    object.field14[3] == 5;
         }},
        {"94", Packets::ChipWindow(0, 7, {1, 2, 3}),
         [&]
         {
             return World().Panels().field78abb00 == 1 && World().Panels().field78abb04 == 7 &&
                    events.mutoNumbers == std::array<std::uint16_t, 3>{1, 2, 3};
         }},
        {"95", Packets::ChipCount(9), [&] { return World().Panels().field78abb04 == 9; }},
        {"96", Packets::MutoNumbers({4, 5, 6}),
         [&] { return events.mutoNumbers == std::array<std::uint16_t, 3>{4, 5, 6}; }},
        {"9D", Packets::SerialResult("AB12"),
         [&] { return events.serial[0] == std::byte{'A'} && events.serial[3] == std::byte{'2'}; }},
        {"F3 22", Packets::EventTime(2, 600),
         [&] { return m_world->GuildBattle().timeKind == 2 && m_world->GuildBattle().timeValue == 600; }},
        {"F3 24", Packets::GuildWarOutcome(1, "uno", 30, "dos", 20),
         [&]
         {
             const auto& outcome = m_world->GuildBattle().guildWarOutcome;
             return outcome.present == 1 && outcome.firstName[0] == 'u' && outcome.firstScore == 30 &&
                    outcome.secondName[0] == 'd' && outcome.secondScore == 20;
         }},
        {"B2", Packets::Castle(0x1a, Flags), [&] { return castle.taxes.chaosBox == 7; }},
        {"B7", Packets::SiegeWeaponOpen(0x1234, 2),
         [&] { return castle.siegeBattleUi.weaponKey == 0x1234 && World().Panels().delegated.siegeWeapon == 2; }},
        {"B9", Packets::HuntZone(1, true, 1000, 5000, 10),
         [&]
         {
             return castle.huntZone.allowed == 1 && castle.huntZone.fee == 1000 && castle.huntZone.max == 5000 &&
                    castle.huntZone.step == 10;
         }},
        {"BD", Packets::Crywolf(0x02, Altars),
         [&]
         {
             const auto& ui = m_world->Crywolf().ui;
             return ui.light == 0x12345678 && ui.altars == std::array<std::uint8_t, 5>{1, 2, 3, 4, 5};
         }},
        {"B3", Packets::NpcList(1, Records),
         [&]
         {
             const auto at = CastleSiege::GateRecordsAt + CastleSiege::NpcRecordBytes;
             return castle.data.U32(at + CastleSiege::RecordLife) == 77;
         }},
        {"B4", Packets::SiegeGuildList(1, Siege),
         [&]
         {
             const auto& rows = castle.registration.siegeGuilds;
             return rows.size() == 1 && rows.front().marks == 12;
         }},
        {"B5", Packets::RegisteredGuildList(1, Registered),
         [&]
         {
             const auto& rows = castle.registration.registeredGuilds;
             return rows.size() == 1 && rows.front().name[0] == 'C';
         }},
        {"B6", Packets::MinimapPoints(Points),
         [&]
         {
             const std::vector<std::array<std::uint8_t, 3>> point{{0, 10, 20}};
             return castle.siegePanel.members == point;
         }},
        {"BB", Packets::MinimapMembers(Members),
         [&]
         {
             const std::vector<std::array<std::uint8_t, 3>> both{{0, 10, 20}, {4, 30, 40}};
             return castle.siegePanel.members == both;
         }},
        {"B8 01", Packets::KillCount(5), [&] { return m_world->Hero().byte372 == 5; }},
    };
    ASSERT_TRUE(events.eventObject.has_value());
    for (const PacketCase& row : cases)
    {
        SCOPED_TRACE(row.name);
        EXPECT_FALSE(row.written()) << "the field already holds the packet's value";
        Receive(row.packet);
        EXPECT_FALSE(m_pollFailure.has_value()) << *m_pollFailure;
        EXPECT_TRUE(row.written());
    }
}
} // namespace
} // namespace Client::Tests
