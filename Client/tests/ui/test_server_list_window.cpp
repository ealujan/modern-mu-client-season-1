#include "FrontEnd/ServerListWindow.h"

#include "Core/PixelSize.h"
#include "Tables/TextTable.h"
#include "Input/InputState.h"
#include "Protocol/Session/ServerList.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/UiImage.h"
#include "Render/PackedColor.h"
#include "Assets/SceneTextures.h"
#include "FrontEnd/ServerListModel.h"
#include "Ui/Widget.h"
#include "support/LongTexts.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"
#include "FrontEnd/LoginViews.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

using Client::Render::PackedColor;

// Client::FrontEnd::ServerListWindow: the list window (0x6451d0, 0x645520, 0x6456c0, 0x645860, 0x645e10, in the
// step, and 0x6463b0; CL5.5). 21 group buttons in two columns of 10 and one centered below, and the chosen group's
// server buttons in the middle: 20, one per number, where the original has 16 (Q-C63). Around, the server_deco_all
// frame, and below the box with the chosen group's description. All in pixels, centered as 0x65f300 places it.
namespace
{
using Client::Core::PixelSize;
using Client::FrontEnd::DescriptionHeight;
using Client::FrontEnd::GroupServers;
using Client::FrontEnd::LayoutServerList;
using Client::FrontEnd::LayoutServerListFrame;
using Client::FrontEnd::ServerClick;
using Client::FrontEnd::ServerListFrame;
using Client::FrontEnd::ServerListLayout;
using Client::FrontEnd::ServerListWindow;
using Client::Input::InputState;
using Client::Protocol::Session::ServerEntry;
using Client::Render::TextureSlot;
using Client::Render::UiImage;
using Client::Render::Text::FontKind;
using Client::Render::Text::TextColors;
using Client::Render::Text::TextStyle;
using Client::Tests::ClickAt;
using Client::Ui::Rect;

constexpr PixelSize Screen640{640, 480};
constexpr PixelSize Screen1024{1024, 768};

// The description box height (+0x3064): 10 lines of the buffer height of server_ex02 (slot 0x19, 6 × 4 in an 8 × 4
// buffer) plus 6 and 6: 52.
constexpr int Description = 52;

// The buffers of the lab's textures, for the UVs; each button's size is the binary's, not the texture's.
// server_deco_all (0xf) is 159 × 95, server_ex03 (0x17) 4 × 4 and server_ex01 (0x18) 512 × 12.
Client::Ui::TextureSizes LabSizes()
{
    return Client::Tests::FakeTextureSizes({{0xc, {128, 128}},
                                            {0xd, {256, 128}},
                                            {0xe, {256, 4}},
                                            {0xf, {256, 128}},
                                            {0x17, {4, 4}},
                                            {0x18, {512, 16}},
                                            {0x19, {8, 4}}});
}

// The description box at 640 × 480: 512 wide, 23 to the left of the window and at the bottom.
constexpr Rect Box640{.x = 64, .y = 440, .width = 512, .height = Description};

// Synthetic texts at the list's indices: the names of groups 20 and 19 and the load ones.
Client::Tables::TextTable ListTexts()
{
    return Client::Tests::MakeTextTable(
        {{1829, "Twenty"}, {552, "Nineteen"}, {560, "Full"}, {561, "Busy"}, {562, "Free"}});
}

// A step with a click at (x, y), with the edges cleared afterwards.
std::optional<ServerClick> ClickOn(ServerListWindow& window, int x, int y, PixelSize screen = Screen640)
{
    InputState input;
    ClickAt(input, x, y);
    return window.Step(input, screen);
}

int MiddleX(const Rect& rect)
{
    return rect.x + rect.width / 2;
}

int MiddleY(const Rect& rect)
{
    return rect.y + rect.height / 2;
}

Rect Area(const UiImage& image)
{
    return Rect{.x = image.x, .y = image.y, .width = image.width, .height = image.height};
}

// 0x6451d0: the box height is 10 times the buffer height of slot 0x19 plus 12.
TEST(ServerListWindowTest, TheDescriptionIsTenLinesOfItsTexture)
{
    EXPECT_EQ(DescriptionHeight(Client::Assets::TextureBufferSize{8, 4}), Description);
    EXPECT_EQ(DescriptionHeight(Client::Assets::TextureBufferSize{8, 8}), 92);
}

// The window is 465 × (16 · 26 + 26 + 52 + 10) = 465 × 504, and 0x65f300 puts it at ((W − 465) / 2, (H − 504) / 2)
// with C division: at 640 × 480, (87, -12). The group buttons go in two columns from row
// y + 504 − 11 · 26 − 52 − 10, the 20 in the middle and below.
TEST(ServerListWindowTest, ItIsCenteredInPixels)
{
    const ServerListLayout small = LayoutServerList(Screen640, Description, 0);
    EXPECT_EQ(small.window, (Rect{.x = 87, .y = -12, .width = 465, .height = 504}));
    EXPECT_EQ(small.groupButtons[0], (Rect{.x = 87, .y = 144, .width = 108, .height = 26}));
    EXPECT_EQ(small.groupButtons[9], (Rect{.x = 87, .y = 378, .width = 108, .height = 26}));
    EXPECT_EQ(small.groupButtons[10], (Rect{.x = 444, .y = 144, .width = 108, .height = 26}));
    EXPECT_EQ(small.groupButtons[19], (Rect{.x = 444, .y = 378, .width = 108, .height = 26}));
    EXPECT_EQ(small.groupButtons[20], (Rect{.x = 265, .y = 409, .width = 108, .height = 26}));

    const ServerListLayout large = LayoutServerList(Screen1024, Description, 0);
    EXPECT_EQ(large.window, (Rect{.x = 279, .y = 132, .width = 465, .height = 504}));
    EXPECT_EQ(large.groupButtons[0], (Rect{.x = 279, .y = 288, .width = 108, .height = 26}));
    EXPECT_EQ(large.groupButtons[20], (Rect{.x = 457, .y = 553, .width = 108, .height = 26}));
}

// 0x6456c0: the server ones go at x + 136, from the row of the first group one; with 10 or more, the last ends where
// row 10 does, and the earlier ones move up. The load bar, at (+16, +19).
TEST(ServerListWindowTest, TheServerButtonsGoInTheMiddle)
{
    const ServerListLayout three = LayoutServerList(Screen640, Description, 3);
    EXPECT_EQ(three.serverButtons[0], (Rect{.x = 223, .y = 144, .width = 193, .height = 26}));
    EXPECT_EQ(three.serverButtons[2], (Rect{.x = 223, .y = 196, .width = 193, .height = 26}));
    EXPECT_EQ(three.loadBars[2], (Rect{.x = 239, .y = 215, .width = 160, .height = 4}));

    const ServerListLayout ten = LayoutServerList(Screen640, Description, 10);
    EXPECT_EQ(ten.serverButtons[0].y, 144);

    const ServerListLayout sixteen = LayoutServerList(Screen640, Description, 16);
    EXPECT_EQ(sixteen.serverButtons[0].y, -12);
    EXPECT_EQ(sixteen.serverButtons[15].y, 378);
}

// Q-C63: the original builds one button per server, but has 16; MuRet has 20 and shows them all. With 20, the first
// moves up to row 10's minus 10 rows: at 1024 × 768, 288 + 260 − 520 = 28.
TEST(ServerListWindowTest, ShowsTheTwentyServersOfAGroup)
{
    const ServerListLayout layout = LayoutServerList(Screen1024, Description, 20);
    EXPECT_EQ(layout.serverButtons[0].y, 28);
    EXPECT_EQ(layout.serverButtons[19].y, 522);

    std::vector<ServerEntry> list;
    for (std::uint16_t i = 0; i < 20; ++i)
    {
        list.push_back(ServerEntry{static_cast<std::uint16_t>(400 + i), 0});
    }
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(list));
    ASSERT_EQ(ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]), Screen1024),
              std::nullopt);
    const std::optional<ServerClick> last =
        ClickOn(window, MiddleX(layout.serverButtons[19]), MiddleY(layout.serverButtons[19]), Screen1024);
    ASSERT_TRUE(last.has_value());
    EXPECT_EQ(last->code, 419);

    window.Open(GroupServers(list));
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]), Screen1024);
    std::size_t serverLabels = 0;
    for (const Client::FrontEnd::ServerButtonView& server : window.View(Screen1024).servers)
    {
        if (server.button.label.starts_with("Twenty-"))
        {
            ++serverLabels;
        }
    }
    EXPECT_EQ(serverLabels, 20u);
}

// 0x645e10: a click on a group chooses it and shows its servers; one on a server with a load under 100 closes the
// list and chooses it, with its code.
TEST(ServerListWindowTest, AClickOnAServerChoosesItsCode)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {401, 30}, {380, 0}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 2);

    EXPECT_EQ(ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0])), std::nullopt);
    EXPECT_EQ(window.Selected(), std::optional<std::size_t>{std::size_t{0}});

    const std::optional<ServerClick> chosen =
        ClickOn(window, MiddleX(layout.serverButtons[1]), MiddleY(layout.serverButtons[1]));
    ASSERT_TRUE(chosen.has_value());
    EXPECT_EQ(chosen->kind, ServerClick::Kind::Chosen);
    EXPECT_EQ(chosen->code, 401);
    EXPECT_FALSE(window.IsOpen());
}

// 0x645860 with each F4 06: +0x3138 is written only by the build (0x6454a3) and the click (0x645e89), so the list that
// comes back after a cancelled login shows the chosen group again, with the new list's servers.
TEST(ServerListWindowTest, ANewListKeepsTheChosenGroupWithItsNewServers)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {401, 30}, {380, 0}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 2);
    ASSERT_EQ(ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0])), std::nullopt);
    ASSERT_EQ(window.Selected(), std::optional<std::size_t>{std::size_t{0}});
    window.Close();

    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {401, 60}, {380, 0}}));

    EXPECT_EQ(window.Selected(), std::optional<std::size_t>{std::size_t{0}});
    const std::optional<ServerClick> chosen =
        ClickOn(window, MiddleX(layout.serverButtons[1]), MiddleY(layout.serverButtons[1]));
    ASSERT_TRUE(chosen.has_value());
    EXPECT_EQ(chosen->kind, ServerClick::Kind::Chosen);
    EXPECT_EQ(chosen->code, 401);
}

// 0x6454a3, in the build of each entry to the login (0x6451d0 from 0x65f3e4): no group chosen.
TEST(ServerListWindowTest, ArmingForgetsTheChosenGroup)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {380, 0}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 2);
    ASSERT_EQ(ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0])), std::nullopt);
    ASSERT_EQ(window.Selected(), std::optional<std::size_t>{std::size_t{0}});

    window.Arm();

    EXPECT_FALSE(window.IsOpen());
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {380, 0}}));
    EXPECT_EQ(window.Selected(), std::nullopt);
}

// Until a group is chosen there are no server buttons (+0x3138 starts at -1), and a click outside everything chooses
// nothing.
TEST(ServerListWindowTest, AClickOutsideChoosesNothing)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 1);

    EXPECT_EQ(ClickOn(window, MiddleX(layout.serverButtons[0]), MiddleY(layout.serverButtons[0])), std::nullopt);
    EXPECT_EQ(window.Selected(), std::nullopt);
    EXPECT_EQ(ClickOn(window, 5, 470), std::nullopt);
    EXPECT_EQ(window.Selected(), std::nullopt);
    // A group button without a group (1, with a single group in the list) does not choose either.
    EXPECT_EQ(ClickOn(window, MiddleX(layout.groupButtons[1]), MiddleY(layout.groupButtons[1])), std::nullopt);
    EXPECT_EQ(window.Selected(), std::nullopt);
    EXPECT_TRUE(window.IsOpen());
}

// With a load of 100 to 127, the click opens notice 0x63 and the list stays; with 128 or more it does nothing.
TEST(ServerListWindowTest, AFullServerIsNotChosen)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 100}, {401, 128}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 2);
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));

    const std::optional<ServerClick> busy =
        ClickOn(window, MiddleX(layout.serverButtons[0]), MiddleY(layout.serverButtons[0]));
    ASSERT_TRUE(busy.has_value());
    EXPECT_EQ(busy->kind, ServerClick::Kind::Full);
    EXPECT_EQ(busy->code, 400);
    EXPECT_TRUE(window.IsOpen());

    EXPECT_EQ(ClickOn(window, MiddleX(layout.serverButtons[1]), MiddleY(layout.serverButtons[1])), std::nullopt);
    EXPECT_TRUE(window.IsOpen());
}

// A group of one server has a single button, without a number: "%s%s %s".
TEST(ServerListWindowTest, AGroupOfOneHasOneButton)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{380, 120}}));
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 1);
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));

    const Client::FrontEnd::ServerListView view = window.View(Screen640);
    std::vector<std::string> labels;
    for (const Client::Ui::ButtonView& group : view.groups)
        labels.push_back(group.label);
    for (const Client::FrontEnd::ServerButtonView& server : view.servers)
        labels.push_back(server.button.label);
    // 380 is number 1 of group 19, at slot 10: non-PvP.
    EXPECT_EQ(labels, (std::vector<std::string>{"Nineteen", "Nineteen(Non-PVP) Busy"}));
}

// A skin may write a server's name, its state and its load apart, and keep the place of the longest group: the list
// does not move when another group is chosen.
TEST(ServerListWindowTest, TheViewHoldsAServersNameAndStateApart)
{
    const auto texts = ListTexts();
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {401, 120}, {380, 40}}));
    const Client::FrontEnd::ServerListView before = window.View(Screen640);
    EXPECT_EQ(before.chosen, -1);
    EXPECT_EQ(before.mostServers, 2);
    // (480 - 245) * 2 / 3, the login window's top, and half of it.
    EXPECT_EQ(before.loginMiddle, 278);

    const ServerListLayout layout = LayoutServerList(Screen640, Description, 1);
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));
    const Client::FrontEnd::ServerListView two = window.View(Screen640);
    EXPECT_EQ(two.chosen, 0);
    ASSERT_EQ(two.servers.size(), 2u);
    EXPECT_EQ(two.servers[0].name, "Twenty-1");
    EXPECT_EQ(two.servers[0].loadText, "Free");
    EXPECT_EQ(two.servers[0].load, 10);
    EXPECT_EQ(two.servers[1].name, "Twenty-2");
    EXPECT_EQ(two.servers[1].loadText, "Busy");
    EXPECT_EQ(two.servers[1].load, 100);

    ClickOn(window, MiddleX(layout.groupButtons[1]), MiddleY(layout.groupButtons[1]));
    const Client::FrontEnd::ServerListView one = window.View(Screen640);
    EXPECT_EQ(one.chosen, 1);
    EXPECT_NE(two.chosenFlip, before.chosenFlip);
    EXPECT_NE(one.chosenFlip, two.chosenFlip);
    EXPECT_EQ(one.mostServers, 2);
    ASSERT_EQ(one.servers.size(), 1u);
    EXPECT_EQ(one.servers[0].name, "Nineteen");
}

// 0x645679..0x6456a7: the box goes at (x − (512 − 465) / 2, y + 504 − 52), 23 to the left of the window and at the
// bottom.
TEST(ServerListWindowTest, TheDescriptionBoxIsCenteredUnderTheWindow)
{
    EXPECT_EQ(LayoutServerList(Screen640, Description, 0).description, Box640);
    EXPECT_EQ(LayoutServerList(Screen1024, Description, 3).description,
              (Rect{.x = 256, .y = 584, .width = 512, .height = Description}));
}

// Each server_deco_all piece puts its point on a corner of a group button. At 640 × 480: the left one, (8, 19) at
// (87, 144), top left of 0; the right one, (60, 19) at (552, 144), top right of 10; the mark of 3, (1, 2) at
// (195, 222), and that of 12, (23, 2) at (444, 196). Those that do not start at (0, 0) of the texture carry their
// frame (0x647260).
TEST(ServerListWindowTest, TheFramePiecesPutTheirPointOnTheButtons)
{
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 0);
    const ServerListFrame left = LayoutServerListFrame(layout, 21, std::size_t{3}, LabSizes());
    ASSERT_TRUE(left.corners[0] && left.corners[1] && left.markers[0]);
    EXPECT_EQ(left.corners[0]->slot, TextureSlot{0xf});
    EXPECT_EQ(Area(*left.corners[0]), (Rect{.x = 79, .y = 125, .width = 68, .height = 95}));
    EXPECT_EQ(left.corners[0]->frameTop, std::nullopt);
    EXPECT_EQ(Area(*left.corners[1]), (Rect{.x = 492, .y = 125, .width = 68, .height = 95}));
    EXPECT_EQ(left.corners[1]->frameLeft, 68);
    EXPECT_EQ(left.corners[1]->frameTop, 0);
    EXPECT_EQ(Area(*left.markers[0]), (Rect{.x = 194, .y = 220, .width = 23, .height = 29}));
    EXPECT_EQ(left.markers[0]->frameLeft, 136);
    EXPECT_EQ(left.markers[0]->frameTop, 0);
    EXPECT_FALSE(left.markers[1]);

    const ServerListFrame right = LayoutServerListFrame(layout, 21, std::size_t{12}, LabSizes());
    ASSERT_TRUE(right.markers[1]);
    EXPECT_FALSE(right.markers[0]);
    EXPECT_EQ(Area(*right.markers[1]), (Rect{.x = 421, .y = 194, .width = 23, .height = 29}));
    EXPECT_EQ(right.markers[1]->frameLeft, 136);
    EXPECT_EQ(right.markers[1]->frameTop, 30);
}

// 0x645c70: the right piece, with more than 10 group buttons; 0x645ca0: the mark, with the chosen one from 0 to 19,
// and none with the 20 or with nothing chosen.
TEST(ServerListWindowTest, SomePiecesDependOnTheGroups)
{
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 0);
    const ServerListFrame ten = LayoutServerListFrame(layout, 10, std::size_t{9}, LabSizes());
    EXPECT_TRUE(ten.corners[0]);
    EXPECT_FALSE(ten.corners[1]);
    EXPECT_TRUE(ten.markers[0]);

    const ServerListFrame eleven = LayoutServerListFrame(layout, 11, std::nullopt, LabSizes());
    EXPECT_TRUE(eleven.corners[1]);
    EXPECT_FALSE(eleven.markers[0] || eleven.markers[1]);

    EXPECT_TRUE(LayoutServerListFrame(layout, 21, std::size_t{19}, LabSizes()).markers[1]);
    const ServerListFrame twenty = LayoutServerListFrame(layout, 21, std::size_t{20}, LabSizes());
    EXPECT_FALSE(twenty.markers[0] || twenty.markers[1]);
}

// 0x645860: on choosing group k, text 1717 + k in two lines of 83 bytes; 0x6463b0 draws them at (+11, +12) and
// (+11, +32) of the box, converted to 640 × 480, in white and with no background. A new list builds it again for the
// group that stays chosen (+0x3138).
TEST(ServerListWindowTest, ItDrawsTheDescriptionOfTheChosenGroup)
{
    const std::string first = std::string(76, 'a') + " ";
    const std::string second(20, 'b');
    auto texts = Client::Tests::MakeTextTable({{1829, "Twenty"}, {562, "Free"}, {1717, first + second}});
    ServerListWindow window(LabSizes(), &texts);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}}));
    EXPECT_TRUE(window.Description().empty());
    const ServerListLayout small = LayoutServerList(Screen640, Description, 1);
    ClickOn(window, MiddleX(small.groupButtons[0]), MiddleY(small.groupButtons[0]));
    EXPECT_EQ(window.Description(), (std::vector<std::string>{first, second}));

    // What the view gives the document: the two lines, at its own box.
    const Client::FrontEnd::ServerListView view = window.View(Screen640);
    EXPECT_EQ(view.description, (std::vector<std::string>{first, second}));
    EXPECT_TRUE(view.descriptionShown);
    EXPECT_TRUE(view.anyDescription);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}}));
    EXPECT_EQ(window.Description(), (std::vector<std::string>{first, second}));
    EXPECT_EQ(window.View(Screen640).description.size(), 2u);
}

// In the original button k is slot 4 + k, and 1717 + k is that slot's description. MuRet shows the groups of every
// slot (Q-C62): the description is that of the group's slot, 1717 + slot − 4, and not the button's. 380 is in group
// 19, at slot 10: 1723, only on button 0 or on 1 after group 20.
TEST(ServerListWindowTest, TheDescriptionIsTheOneOfTheSlot)
{
    auto texts = Client::Tests::MakeTextTable({{1829, "Twenty"},
                                               {552, "Nineteen"},
                                               {562, "Free"},
                                               {1717, "Slot four"},
                                               {1718, "Slot five"},
                                               {1723, "Slot ten"}});
    ServerListWindow window(LabSizes(), &texts);
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 1);

    window.Open(GroupServers(std::vector<ServerEntry>{{380, 0}}));
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));
    EXPECT_EQ(window.Description(), (std::vector<std::string>{"Slot ten"}));

    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {380, 0}}));
    ClickOn(window, MiddleX(layout.groupButtons[1]), MiddleY(layout.groupButtons[1]));
    EXPECT_EQ(window.Description(), (std::vector<std::string>{"Slot ten"}));
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));
    EXPECT_EQ(window.Description(), (std::vector<std::string>{"Slot four"}));
}

// Group 20's three texts go with its name in the file: a language that gives another group the same name does not show
// them there, nor does one that renames the 20 hide them.
TEST(ServerListWindowTest, GroupTwentyIsTheOneOfTheFilesName)
{
    auto texts = Client::Tests::MakeTextTable(
        {{1829, "Twenty"}, {552, "Nineteen"}, {562, "Free"}, {565, "one"}, {566, "two"}, {567, "three"}});
    const auto catalog = Client::Tests::CatalogOf(Client::Tests::PoEntry(1829, "Twenty", "Ultimo") +
                                                  Client::Tests::PoEntry(552, "Nineteen", "Ultimo"));
    texts.Translate(&catalog);
    ServerListWindow window(LabSizes(), &texts);
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 1);
    window.Open(GroupServers(std::vector<ServerEntry>{{400, 10}, {380, 0}}));

    ClickOn(window, MiddleX(layout.groupButtons[1]), MiddleY(layout.groupButtons[1]));
    EXPECT_TRUE(window.View(Screen640).groupTwenty.empty());
    ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0]));
    EXPECT_EQ(window.View(Screen640).groupTwenty, (std::vector<std::string>{"one", "two", "three"}));
}

// A document that keeps the descriptions' room asks for them all, whatever is chosen.
TEST(ServerListWindowTest, TheListSaysWhetherAGroupHasADescription)
{
    const auto anyWith = [](std::map<std::size_t, std::string> texts, std::uint16_t server)
    {
        texts.emplace(1829, "Twenty");
        texts.emplace(552, "Nineteen");
        const auto table = Client::Tests::MakeTextTable(texts);
        ServerListWindow window(LabSizes(), &table);
        window.Open(GroupServers(std::vector<ServerEntry>{{server, 0}}));
        return window.View(Screen640).anyDescription;
    };
    EXPECT_FALSE(anyWith({}, 380));
    EXPECT_TRUE(anyWith({{1723, "Slot ten"}}, 380));
    EXPECT_FALSE(anyWith({{1718, "Slot five"}}, 380));
    EXPECT_FALSE(anyWith({}, 400));
    EXPECT_TRUE(anyWith({{565, "one"}}, 400));
    EXPECT_FALSE(anyWith({{565, "one"}}, 380));
}

TEST(ServerListWindowTest, AClosedWindowDoesNothing)
{
    ServerListWindow window(LabSizes(), nullptr);
    const ServerListLayout layout = LayoutServerList(Screen640, Description, 0);

    EXPECT_FALSE(window.IsOpen());
    EXPECT_EQ(ClickOn(window, MiddleX(layout.groupButtons[0]), MiddleY(layout.groupButtons[0])), std::nullopt);
    EXPECT_TRUE(window.View(Screen640).groups.empty());
}
} // namespace
