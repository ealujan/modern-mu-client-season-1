#include "Kernel/WorldObjectPicking.h"

#include "Kernel/WorldObject.h"
#include "Maps/MapId.h"
#include "Models/ObjectState.h"
#include "Models/RayPicking.h"

#include <glm/ext/vector_float3.hpp>

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// 0x59eb90, the search of the objects of 0x7d34818's registry under the mouse, and the object of an entry (+8).
namespace
{
using Client::Kernel::PickTheObject;
using Client::Kernel::RegisteredObject;
using Client::Kernel::WorldObject;
using Client::Kernel::WorldObjectIdentity;
using Client::Kernel::WorldObjectRegistrations;

constexpr float SeenLight = 0.2f;
constexpr float PickedLight = 1.5f;
constexpr float Untouched = 0.7f;
// The mouse segment, straight down over (500, 500).
const glm::vec3 Origin{500.0f, 500.0f, 1000.0f};
const glm::vec3 End{500.0f, 500.0f, -1000.0f};
const Client::Models::Box UnderTheMouse{{450.0f, 450.0f, 0.0f}, {550.0f, 550.0f, 80.0f}};
const Client::Models::Box Elsewhere{{2000.0f, 2000.0f, 0.0f}, {2100.0f, 2100.0f, 80.0f}};

class WorldObjectPickingTest : public ::testing::Test
{
protected:
    // An object of identity `identity`, seen with +0x58 at −1 and the light 0.7, registered in entry `entry`.
    WorldObject& Add(std::size_t entry, WorldObjectIdentity identity, const Client::Models::Box& box)
    {
        WorldObject& object = m_objects.emplace_back();
        object.identity = identity;
        object.seen = true;
        object.state.hiddenMesh = Client::Models::NoHiddenMesh;
        object.light = glm::vec3(Untouched);
        object.pickBox = box;
        m_registrations.entries[entry] = {.active = 1, .object = identity};
        return object;
    }

    [[nodiscard]] std::int32_t Pick(bool siegeActive = false, Client::Maps::MapId map = Client::Maps::LorenciaMap)
    {
        return PickTheObject(m_objects, m_registrations, Origin, End, siegeActive, map);
    }

    [[nodiscard]] glm::vec3 LightOf(std::size_t index) const
    {
        return m_objects[index].light;
    }

    std::vector<WorldObject> m_objects;
    WorldObjectRegistrations m_registrations;
};

// 0x59eb99..0x59ebd7 and 0x59ebeb..0x59ec4a: every active entry whose object is seen with +0x58 at −1 gets 0.2; the
// first one whose box touches the segment gets 1.5, whatever its +0x58, and its index is returned. The later hit
// keeps 0.2, and an unseen object or an inactive entry is not looked at.
TEST_F(WorldObjectPickingTest, TheFirstSeenObjectUnderTheMouseIsPickedAndTheOthersDim)
{
    m_objects.reserve(6);
    Add(0, 10, Elsewhere);
    Add(1, 11, UnderTheMouse).state.hiddenMesh = 2;
    Add(2, 12, UnderTheMouse);
    Add(3, 13, UnderTheMouse).seen = false;
    Add(4, 14, UnderTheMouse);
    m_registrations.entries[4].active = 0;
    Add(5, 15, Elsewhere).state.hiddenMesh = Client::Kernel::HiddenObject;

    EXPECT_EQ(Pick(), 1);
    EXPECT_EQ(LightOf(0), glm::vec3(SeenLight));
    EXPECT_EQ(LightOf(1), glm::vec3(PickedLight));
    EXPECT_EQ(LightOf(2), glm::vec3(SeenLight));
    EXPECT_EQ(LightOf(3), glm::vec3(Untouched));
    EXPECT_EQ(LightOf(4), glm::vec3(Untouched));
    EXPECT_EQ(LightOf(5), glm::vec3(Untouched));
}

// Any active entry counts, not only 1, and the registry's order decides, not the objects'.
TEST_F(WorldObjectPickingTest, TheRegistryOrderDecides)
{
    m_objects.reserve(2);
    Add(7, 20, UnderTheMouse);
    Add(3, 21, UnderTheMouse);
    m_registrations.entries[3].active = 2;

    EXPECT_EQ(Pick(), 3);
    EXPECT_EQ(LightOf(0), glm::vec3(SeenLight));
    EXPECT_EQ(LightOf(1), glm::vec3(PickedLight));
}

// Nothing under the mouse: −1, with the seen ones dimmed.
TEST_F(WorldObjectPickingTest, WithoutAHitNothingIsPicked)
{
    Add(0, 10, Elsewhere);
    EXPECT_EQ(Pick(), -1);
    EXPECT_EQ(LightOf(0), glm::vec3(SeenLight));
}

// 0x59ebd9..0x59ebe9: with the siege byte (0x4294b0) on map 30 the search ends after dimming; on another map, or
// without the byte, it picks.
TEST_F(WorldObjectPickingTest, TheSiegeStopsThePickOnMap30)
{
    Add(0, 10, UnderTheMouse);
    EXPECT_EQ(Pick(true, Client::Maps::CastleSiegeMap), -1);
    EXPECT_EQ(LightOf(0), glm::vec3(SeenLight));
    EXPECT_EQ(Pick(false, Client::Maps::CastleSiegeMap), 0);
    EXPECT_EQ(Pick(true), 0);
    EXPECT_EQ(LightOf(0), glm::vec3(PickedLight));
}

// The entry's +8 is an identity: an entry outside the 200, or whose object is not among the map's, has none, and the
// search skips it.
TEST_F(WorldObjectPickingTest, AnEntryWithoutItsObjectIsSkipped)
{
    Add(1, 11, UnderTheMouse);
    m_registrations.entries[0] = {.active = 1, .object = 99};

    EXPECT_EQ(RegisteredObject(m_objects, m_registrations, -1), nullptr);
    EXPECT_EQ(RegisteredObject(m_objects, m_registrations, 200), nullptr);
    EXPECT_EQ(RegisteredObject(m_objects, m_registrations, 0), nullptr);
    EXPECT_EQ(RegisteredObject(m_objects, m_registrations, 1), &m_objects[0]);
    EXPECT_EQ(Pick(), 1);
}
} // namespace
