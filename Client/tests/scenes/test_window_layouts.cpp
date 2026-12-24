#include "Kernel/WindowLayouts.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>

namespace Client::Kernel
{
namespace
{
// The defaults are the ported constants, written here as the steps (0x5e4510, 0x424759, 0x41b5a0) and the draws
// (0x5ee2e0, 0x424160, 0x41ca40) have them: a document that moves a box changes the layout, never these.
constexpr LayoutBox Box(std::int32_t left, std::int32_t top, std::int32_t width, std::int32_t height)
{
    return LayoutBox{left, top, width, height};
}

TEST(WindowLayoutsTest, TheDefaultCharacterLayoutIsTheOriginals)
{
    const CharacterLayout layout;

    EXPECT_EQ(layout.window, Box(450, 0, 190, 433));
    // The four stats' buttons 60 apart, and the Dark Lord's leadership one under them.
    EXPECT_EQ(layout.points[0], Box(125, 115, 24, 24));
    EXPECT_EQ(layout.points[1], Box(125, 175, 24, 24));
    EXPECT_EQ(layout.points[2], Box(125, 235, 24, 24));
    EXPECT_EQ(layout.points[3], Box(125, 295, 24, 24));
    EXPECT_EQ(layout.points[4], Box(125, 355, 24, 24));
    EXPECT_EQ(layout.close, Box(25, 395, 24, 24));
}

TEST(WindowLayoutsTest, TheDefaultPetLayoutIsTheOriginals)
{
    const PetLayout layout;

    EXPECT_EQ(layout.window, Box(260, 0, 190, 433));
    EXPECT_EQ(layout.button, Box(535, 395, 24, 24));
    EXPECT_EQ(layout.tabs[0], Box(15, 67, 49, 16));
    EXPECT_EQ(layout.tabs[1], Box(60, 67, 49, 16));
    EXPECT_EQ(layout.chosenTabs[0], Box(15, 63, 49, 20));
    EXPECT_EQ(layout.chosenTabs[1], Box(60, 63, 49, 20));
    // The click is at x + 20 (0x424759); the art is drawn at x + 25 (0x424cc8).
    EXPECT_EQ(layout.close, Box(20, 395, 24, 24));
    EXPECT_EQ(layout.commands[0], Box(24, 260, 22, 26));
    EXPECT_EQ(layout.commands[1], Box(24, 288, 22, 26));
    EXPECT_EQ(layout.commands[2], Box(24, 316, 22, 26));
    EXPECT_EQ(layout.commands[3], Box(24, 344, 22, 26));
}

TEST(WindowLayoutsTest, TheDefaultQuestLayoutIsTheOriginals)
{
    const QuestLayout layout;

    EXPECT_EQ(layout.alone, Box(450, 0, 190, 433));
    EXPECT_EQ(layout.beside, Box(260, 0, 190, 433));
    EXPECT_EQ(layout.button, Box(505, 395, 24, 24));
    EXPECT_EQ(layout.close, Box(25, 395, 24, 24));
    EXPECT_EQ(layout.finish, Box(35, 355, 120, 24));
    EXPECT_EQ(layout.tabs[0], Box(20, 237, 49, 14));
    EXPECT_EQ(layout.tabs[1], Box(71, 237, 49, 14));
    EXPECT_EQ(layout.tabs[2], Box(122, 237, 49, 14));
    EXPECT_EQ(layout.chosenTabs[0], Box(20, 235, 49, 16));
    EXPECT_EQ(layout.chosenTabs[1], Box(71, 235, 49, 16));
    EXPECT_EQ(layout.chosenTabs[2], Box(122, 235, 49, 16));
    EXPECT_EQ(layout.items, Box(480, 235, 20, 20));
}
} // namespace
} // namespace Client::Kernel
