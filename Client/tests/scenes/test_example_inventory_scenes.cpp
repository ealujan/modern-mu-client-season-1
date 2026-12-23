#include "Input/Key.h"
#include "Kernel/ItemState.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Player/ItemSetState.h"
#include "Render/CanvasTransform.h"
#include "Scenes/GameScene.h"
#include "Tables/GameData.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

// The example skin's inventory in a game scene (skins Task 8): a press where the skin draws a control does what the
// original's does, and nothing where season1 draws it.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Ui::HoveredItem;

constexpr float WindowLeft = 450.0f;
constexpr float BesideLeft = 260.0f;
constexpr std::uint16_t NoItem = 0xffff;
constexpr std::uint16_t Sword = 0x000e;
constexpr std::size_t SwordCell = 2;

class ExampleInventoryScenesTest : public Client::Tests::GuiScene
{
protected:
    [[nodiscard]] std::string SkinName() const override
    {
        return "ejemplo";
    }

    // The set tables, which the tooltips of the worn set items read.
    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &m_data->itemSets->options,
                                              .itemSetTables = &*m_data->itemSets};
    }

    // The inventory open at a level with the repair and the shop, with a sword in the grid.
    void TheWorld() override
    {
        constexpr std::uint16_t RepairLevel = 50;
        Client::Kernel::OwnCharacterRecord& own = m_world->OwnCharacter();
        own.life = 100;
        own.maxLife = 100;
        own.level = RepairLevel;
        for (auto& keys : own.skillKeys)
            keys.fill(0xff);
        own.ClearEquipmentForEntry();
        m_world->Inventory().ClearForInventoryReply();
        Client::Tests::PutInventoryItem(*m_world, SwordCell, Sword, 1, 3);
        // With an item in the chaos box the inventory does not close.
        for (Client::Kernel::ItemState& item : m_world->NpcGrids().chaosBox)
            item.id = NoItem;
        m_world->Panels().inventory = 1;
        // The steps read the places the window's draw leaves.
        Run("open");
    }

    // A gesture at a point from the window's corner.
    void At(Gesture gesture, float x, float y, float windowLeft = WindowLeft)
    {
        (void)Play({gesture, Canvas::Right, {windowLeft + x, y}, Key{}, "press"});
    }

    // At the middle of a cell of the example's grid.
    void AtTheCell(Gesture gesture, int column, int row, float windowLeft = WindowLeft)
    {
        At(gesture, 15.0f + 20.0f * (static_cast<float>(column) + 0.5f),
           193.0f + 20.0f * (static_cast<float>(row) + 0.5f), windowLeft);
    }

    // How much the GUI drew in the last frame: a button that lights, and its help, draw more.
    [[nodiscard]] std::size_t DrawnInTheLastFrame() const
    {
        std::size_t vertices = 0;
        for (const GuiPoint& point : m_guiPoints)
        {
            if (point.frame + 1 == m_target.frames.size())
                vertices += point.vertices;
        }
        return vertices;
    }

    [[nodiscard]] std::size_t DrawnWithTheMouseAt(float x, float y)
    {
        At(Gesture::Hover, x, y);
        return DrawnInTheLastFrame();
    }

    [[nodiscard]] bool IsOpen() const
    {
        return m_world->Panels().inventory != 0;
    }
};

TEST_F(ExampleInventoryScenesTest, TheCrossCloses)
{
    ASSERT_TRUE(DocumentOpen("inventario"));
    At(Gesture::Left, 32.0f, 407.0f);
    EXPECT_TRUE(IsOpen()) << "season1's place";

    At(Gesture::Left, 172.0f, 14.0f);

    EXPECT_FALSE(IsOpen());
}

TEST_F(ExampleInventoryScenesTest, TheRepairAndTheShopTurnOnAndOff)
{
    At(Gesture::Left, 60.0f, 407.0f);
    At(Gesture::Left, 88.0f, 407.0f);
    EXPECT_EQ(m_world->Panels().repairMode, 0) << "season1's place";
    EXPECT_EQ(m_world->Panels().personalShop, 0) << "season1's place";

    At(Gesture::Left, 51.0f, 375.0f);
    EXPECT_NE(m_world->Panels().repairMode, 0);
    At(Gesture::Left, 51.0f, 375.0f);
    EXPECT_EQ(m_world->Panels().repairMode, 0);

    At(Gesture::Left, 139.0f, 375.0f);
    EXPECT_NE(m_world->Panels().personalShop, 0);
    EXPECT_TRUE(IsOpen());
}

// The two are wide: only over them, not in the square of their width, which reaches the zen.
TEST_F(ExampleInventoryScenesTest, TheRepairAndTheShopShowTheirHelpOnlyUnderTheMouse)
{
    const std::size_t none = DrawnWithTheMouseAt(95.0f, 360.0f);
    EXPECT_GT(DrawnWithTheMouseAt(51.0f, 375.0f), none);
    EXPECT_GT(DrawnWithTheMouseAt(139.0f, 375.0f), none);

    EXPECT_EQ(DrawnWithTheMouseAt(51.0f, 386.0f), none) << "under the repair";
    EXPECT_EQ(DrawnWithTheMouseAt(51.0f, 410.0f), none) << "over the zen";
    EXPECT_EQ(DrawnWithTheMouseAt(139.0f, 410.0f), none) << "over the zen's amount";
}

TEST_F(ExampleInventoryScenesTest, TheSetsOptionsOpenUnderTheMouse)
{
    At(Gesture::Hover, 50.0f, 50.0f);
    EXPECT_EQ(m_world->ItemSets().byte9304, 0) << "a box of the equipment";

    At(Gesture::Hover, 120.0f, 15.0f);

    EXPECT_NE(m_world->ItemSets().byte9304, 0);
}

// At the middle of each of the example's twelve boxes; the jewels' and the wings' are where season1 has nothing or
// another box.
TEST_F(ExampleInventoryScenesTest, TheMouseFindsEachWornItemInItsBox)
{
    struct WornItem
    {
        std::uint16_t id = 0;
        float x = 0.0f;
        float y = 0.0f;
    };
    // By slot: the hands, helm, armor, pants, gloves, boots, wings, pet, pendant and the two rings.
    constexpr std::array<WornItem, Client::Kernel::OwnEquipmentSlotCount> Worn{{{0x0a07, 29.0f, 107.0f},
                                                                                {0x0c07, 117.0f, 107.0f},
                                                                                {0x0e03, 73.0f, 53.0f},
                                                                                {0x1003, 73.0f, 107.0f},
                                                                                {0x1203, 73.0f, 161.0f},
                                                                                {0x1403, 29.0f, 161.0f},
                                                                                {0x1603, 117.0f, 161.0f},
                                                                                {0x1800, 139.0f, 53.0f},
                                                                                {0x1a00, 29.0f, 53.0f},
                                                                                {0x1a0c, 161.0f, 93.0f},
                                                                                {0x1a08, 161.0f, 129.0f},
                                                                                {0x1a09, 161.0f, 165.0f}}};
    for (std::size_t slot = 0; slot < Worn.size(); ++slot)
    {
        Client::Kernel::ItemState& item = m_world->OwnCharacter().equipment[slot];
        item.id = Worn[slot].id;
        item.occupied = 1;
        item.durability = 20;
    }
    for (std::size_t slot = 0; slot < Worn.size(); ++slot)
    {
        SCOPED_TRACE(slot);
        At(Gesture::Hover, Worn[slot].x, Worn[slot].y);
        EXPECT_EQ(m_world->GameUi().hoveredItem.place, HoveredItem::Place::Equipment);
        EXPECT_EQ(m_world->GameUi().hoveredItem.index, slot);
    }
}

// The example's grid starts 7 units over season1's, whose top is at 200: a press at 195 takes the sword.
TEST_F(ExampleInventoryScenesTest, TheGridGivesAnItemAndMarksWhereItWouldGo)
{
    At(Gesture::Left, 15.0f + 20.0f * 2.5f, 195.0f);
    ASSERT_GT(m_world->Cursor().count, 0);
    EXPECT_EQ(m_world->Cursor().item.id, Sword);

    AtTheCell(Gesture::Hover, 5, 5);

    constexpr std::size_t Under = 5 + 5 * Client::Kernel::InventoryColumns;
    EXPECT_NE(m_world->Inventory().cells[Under].warning, 0);
}

TEST_F(ExampleInventoryScenesTest, BesideTheCharacterItsPlacesGoWithIt)
{
    m_world->Panels().character = 1;
    Run("beside");

    AtTheCell(Gesture::Left, 2, 1, BesideLeft);
    EXPECT_EQ(m_world->Cursor().item.id, Sword);
}
} // namespace
