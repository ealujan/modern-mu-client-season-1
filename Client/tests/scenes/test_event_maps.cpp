#include "CastleSiege/CastleSiegeState.h"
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

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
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

TEST_F(EventPacketsTest, EachPacketReachesItsHandler)
{
    const Events::EventsState& events = m_world->States().events;
    const CastleSiege::CastleSiegeState& castle = m_world->States().castleSiege;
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
         [&] { return World().Panels().field78abb00 == 1 && World().Panels().field78abb04 == 7; }},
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
        {"BD", Packets::Crywolf(0x02, Altars), [&] { return m_world->Crywolf().ui.light == 0x12345678; }},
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
