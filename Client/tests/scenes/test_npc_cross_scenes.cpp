#include "Kernel/ItemState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Ui/PanelRegistry.h"
#include "support/Bytes.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

// The inventory's cross with an NPC's window beside it, in a game scene: whichever window it is, the click on the cross
// closes the two of them, and it is where the skin puts it.
namespace
{
using Client::Render::Canvas;
using Client::Tests::Gesture;

constexpr float WindowLeft = 450.0f;

// What an NPC opens, by the result of its 0x30.
struct NpcWindow
{
    const char* name = "";
    std::uint8_t talk = 0;
    std::uint32_t panel = 0;
};

constexpr std::array<NpcWindow, 5> NpcWindows{{{"the shop", 0, Client::Ui::NpcShopPanel},
                                               {"the warehouse", 2, Client::Ui::WarehousePanel},
                                               {"the chaos box", 3, Client::Ui::ChaosBoxPanel},
                                               {"Devil Square's NPC", 4, Client::Ui::EventNpcPanel},
                                               {"Blood Castle's NPC", 6, Client::Ui::SecondEventNpcPanel}}};

struct Point
{
    float x = 0.0f;
    float y = 0.0f;
};

// Where a skin's cross takes the click with an NPC's window open, from the inventory's corner, and a point near it, or
// where season1 has it, that does nothing.
struct Cross
{
    const char* skin = "";
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    Point dead;
};

class NpcCrossScenesTest : public Client::Tests::GuiScene, public ::testing::WithParamInterface<Cross>
{
protected:
    [[nodiscard]] std::string SkinName() const override
    {
        return GetParam().skin;
    }

    void TheWorld() override
    {
        constexpr std::uint16_t NoItem = 0xffff;
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.level = 50;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        own.ClearEquipmentForEntry();
        m_world->Inventory().ClearForInventoryReply();
        for (Client::Kernel::ItemState& item : m_world->NpcGrids().chaosBox)
            item.id = NoItem;
        for (Client::Kernel::ItemState& item : m_world->NpcGrids().grid)
            item.id = NoItem;
    }

    // The NPC's answer, and a frame that draws what it opened. The chaos box comes with a notice over it, which takes
    // every click until it is answered: here it is.
    void Talk(const NpcWindow& window)
    {
        Receive(Client::Tests::Bytes({0xc1, 0x08, 0x30, window.talk, 0, 0, 0, 0}));
        m_world->Dialogs().current = 0;
        Run("talk");
        ASSERT_TRUE(IsOpen(window));
    }

    std::vector<std::string> ClickAt(float x, float y)
    {
        return Play({Gesture::Left, Canvas::Right, {WindowLeft + x, y}, Client::Input::Key{}, "press"});
    }

    // The event NPCs' cross sends the C1 03 31 of a closed panel (0x658a04), once. A frame's line ends with what was
    // sent in it.
    static void ExpectTheClosingPacket(const NpcWindow& window, const std::vector<std::string>& frames)
    {
        if ((window.panel & (Client::Ui::EventNpcPanel | Client::Ui::SecondEventNpcPanel)) == 0)
            return;
        const auto closing = [](const std::string& frame) { return frame.ends_with("| sent c10331"); };
        EXPECT_EQ(std::ranges::count_if(frames, closing), 1) << ::testing::PrintToString(frames);
    }

    [[nodiscard]] bool IsOpen(const NpcWindow& window) const
    {
        return (OpenPanels() & window.panel) != 0 && m_world->Panels().inventory != 0;
    }

    [[nodiscard]] bool AllIsClosed(const NpcWindow& window) const
    {
        return (OpenPanels() & window.panel) == 0 && m_world->Panels().inventory == 0;
    }
};

TEST_P(NpcCrossScenesTest, TheCrossClosesTheNpcsWindowAndTheInventory)
{
    const Cross& cross = GetParam();
    for (const NpcWindow& window : NpcWindows)
    {
        SCOPED_TRACE(window.name);
        ASSERT_NO_FATAL_FAILURE(Talk(window));
        (void)ClickAt(cross.dead.x, cross.dead.y);
        EXPECT_TRUE(IsOpen(window)) << "the dead point";

        const std::vector<std::string> first = ClickAt(cross.left + 0.5f, cross.top + 0.5f);
        EXPECT_TRUE(AllIsClosed(window)) << "the first corner";
        ExpectTheClosingPacket(window, first);

        ASSERT_NO_FATAL_FAILURE(Talk(window));
        const std::vector<std::string> last = ClickAt(cross.left + cross.width - 0.5f, cross.top + cross.height - 0.5f);
        EXPECT_TRUE(AllIsClosed(window)) << "the last corner";
        ExpectTheClosingPacket(window, last);
    }
}

// season1's is the original's: 5 units to the right of where the cross takes the click with the inventory alone, so its
// first 5 units do nothing. The skin `movida` has its cross at the top right and no place of its own for this one.
INSTANTIATE_TEST_SUITE_P(EachSkin, NpcCrossScenesTest,
                         ::testing::Values(Cross{"season1", 25.0f, 395.0f, 24.0f, 24.0f, {22.5f, 407.0f}},
                                           Cross{"movida", 160.0f, 4.0f, 20.0f, 16.0f, {37.0f, 407.0f}},
                                           Cross{"ejemplo", 163.0f, 5.0f, 19.0f, 19.0f, {37.0f, 407.0f}}),
                         [](const ::testing::TestParamInfo<Cross>& tested) { return std::string(tested.param.skin); });
} // namespace
