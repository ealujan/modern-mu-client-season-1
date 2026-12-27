#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/SiegePanelState.h"
#include "CastleSiege/SiegeView.h"
#include "Crt/CrtRandom.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelRegistry.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"
#include "support/EventMaps.h"
#include "support/SiegeScenes.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

// The siege's clicks follow their documents' zones (events Task 14): movida moves the weapon's window, the gate's and
// the skill's bar, and each box answers in its new place and not in the old one.
namespace
{
using Client::Render::Canvas;
using Client::Ui::Point;
namespace Packets = Client::Tests::Packets;

constexpr std::uint16_t Key = 0x13d;

class MovedSiegeZonesTest : public Client::Tests::SiegeScene
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return MutableWorld().States().castleSiege;
    }
    void OpenTheWeapon()
    {
        Packet(Packets::SiegeWeaponOpen(Key, 1));
        MutableWorld().Mouse().pendingClick = false;
    }
    void OpenTheGate()
    {
        Packet(Packets::GateOpen(Key));
        MutableWorld().Mouse().pendingClick = false;
    }
    [[nodiscard]] bool WeaponOpen()
    {
        return MutableWorld().Panels().delegated.siegeWeapon != 0;
    }
    [[nodiscard]] bool GateOpen()
    {
        return MutableWorld().Panels().delegated.siegeGate != 0;
    }
    // Whether the mouse over `point` counts as over the interface.
    [[nodiscard]] bool TakesTheMouse(Point point)
    {
        MoveTo(static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f, Canvas::Right);
        Run("over");
        Run("over again");
        return MutableWorld().GameUi().mouseOnUi != 0;
    }
};

TEST_F(MovedSiegeZonesTest, AMovedWeaponWindowTakesItsClicksWhereTheDocumentPutsThem)
{
    OpenTheWeapon();
    Run("drawn");
    EXPECT_FALSE(TakesTheMouse({600, 100}));
    EXPECT_TRUE(TakesTheMouse({260, 100}));
    Click({486, 156});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 0);
    Click({286, 156});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 1);
    Click({345, 232});
    EXPECT_EQ(Castle().siegeBattleUi.weaponChoice, 4);
    Click({482, 407});
    EXPECT_TRUE(WeaponOpen());
    Click({545, 350});
    EXPECT_TRUE(WeaponOpen());
    Click({325, 350});
    EXPECT_FALSE(WeaponOpen());
    OpenTheWeapon();
    Run("drawn");
    Click({282, 407});
    EXPECT_FALSE(WeaponOpen());
}

TEST_F(MovedSiegeZonesTest, AMovedGateWindowTakesItsClicksWhereTheDocumentPutsThem)
{
    OpenTheGate();
    Run("drawn");
    EXPECT_FALSE(TakesTheMouse({600, 100}));
    EXPECT_TRUE(TakesTheMouse({260, 100}));
    Click({482, 407});
    EXPECT_TRUE(GateOpen());
    Click({600, 380});
    EXPECT_TRUE(GateOpen());
    Click({280, 320});
    EXPECT_FALSE(GateOpen());
    OpenTheGate();
    Run("drawn");
    Click({282, 407});
    EXPECT_FALSE(GateOpen());
}

// The original's boxes again until the window is drawn, though the last one was drawn moved.
TEST_F(MovedSiegeZonesTest, AWeaponJustOpenedTakesItsClickInTheOriginalsBox)
{
    // The server's opening and the registry's, the two openers of the weapon's window.
    const auto byTheRegistry = [this]
    {
        Client::Crt::CrtRandom random{1};
        Client::Ui::PanelRegistry panels(MutableWorld(), random);
        ASSERT_TRUE(panels.Open(Client::Ui::SecondSiegeWeaponPanel).HasValue());
        ASSERT_TRUE(WeaponOpen());
    };
    const std::array<std::function<void()>, 2> openers{[this] { OpenTheWeapon(); }, byTheRegistry};
    for (const std::function<void()>& open : openers)
    {
        OpenTheWeapon();
        Run("drawn");
        // The original's close box, which the moved window on the screen does not have. No frame between this opening
        // and the press: without it the zones are still the moved ones.
        MoveTo(482.5f, 407.5f, Canvas::Right);
        Run("there");
        ASSERT_TRUE(WeaponOpen());
        open();
        Button(Client::Input::MouseButton::Left, true);
        Run("down");
        Button(Client::Input::MouseButton::Left, false);
        Run("up");
        EXPECT_FALSE(WeaponOpen());
    }
}

// The commander's panel, with the hero at (175, 205): the map's window starts at (111, 0) at zoom 1 and at (0, 0) at
// zoom 2. The mouse is on the map's corner and on the one 128 units across and down from it.
struct MapOrder
{
    bool zoomedOut;
    Point from;
    std::uint8_t x;
    std::uint8_t y;
};

// The second row, its first order, and a click on the map: the cell sent.
std::pair<int, int> OrderAt(Client::Tests::SiegeScene& scene, Point shift, Point at)
{
    Client::CastleSiege::SiegePanelState& panel = scene.MutableWorld().States().castleSiege.siegePanel;
    panel.targetTtl = 0;
    scene.Click({501 + shift.x, 334});
    scene.Click({526 + shift.x, 334});
    EXPECT_EQ(panel.command, 0);
    scene.Click({at.x + shift.x, at.y});
    EXPECT_EQ(panel.targetTtl, 100) << "nothing was sent";
    return {panel.targetX, panel.targetY};
}

void OpenTheCommandersMap(Client::Tests::SiegeScene& scene, bool zoomedOut,
                          std::uint8_t heroY = Client::Tests::SiegeHomeY)
{
    for (const Client::Tests::SiegeState& state : Client::Tests::SiegeStates())
    {
        if (state.name == "minimapa-2-zoom-1")
            state.open(scene);
    }
    // By hand: the zoom's button stands elsewhere with a skin that moves the panel.
    scene.MutableWorld().States().castleSiege.siegePanel.page = zoomedOut ? 2 : 1;
    scene.MutableWorld().Hero().cellY = heroY;
    scene.Run("drawn");
}

// A unit inside each corner of the map, and its middle, at each zoom: the corners themselves give the cells 0 and 256
// at zoom 2, which a byte keeps as one.
constexpr std::array<MapOrder, 10> MapOrders{{{false, {513, 305}, 112, 255},
                                              {false, {639, 305}, 238, 255},
                                              {false, {513, 431}, 112, 129},
                                              {false, {639, 431}, 238, 129},
                                              {true, {513, 305}, 2, 254},
                                              {true, {639, 305}, 254, 254},
                                              {true, {513, 431}, 2, 2},
                                              {true, {639, 431}, 254, 2},
                                              {false, {576, 368}, 175, 192},
                                              {true, {576, 368}, 128, 128}}};

class MinimapOrdersTest : public Client::Tests::SiegeScene
{
};

TEST_F(MinimapOrdersTest, AnOrderSendsTheCellUnderTheMouse)
{
    for (const MapOrder& order : MapOrders)
    {
        OpenTheCommandersMap(*this, order.zoomedOut);
        EXPECT_EQ(OrderAt(*this, {0, 0}, order.from), std::pair(int{order.x}, int{order.y}))
            << order.zoomedOut << " " << order.from.x << "," << order.from.y;
    }
}

// A hero low in the map moves the map's window down at zoom 1, and the cell sent with it.
TEST_F(MinimapOrdersTest, AHeroLowInTheMapMovesTheCellSent)
{
    OpenTheCommandersMap(*this, false, 100);
    EXPECT_EQ(MutableWorld().States().castleSiege.siegePanel.offsetY, 92);
    EXPECT_EQ(OrderAt(*this, {0, 0}, {576, 368}), std::pair(175, 100));
}

TEST_F(MovedSiegeZonesTest, AMovedMapSendsTheSameCell)
{
    for (const MapOrder& order : MapOrders)
    {
        OpenTheCommandersMap(*this, order.zoomedOut);
        EXPECT_EQ(OrderAt(*this, {-200, 0}, order.from), std::pair(int{order.x}, int{order.y}))
            << order.zoomedOut << " " << order.from.x << "," << order.from.y;
    }
}

// The zoom's button, the opacity and the mouse over the panel answer in their new places only, and the map's box keeps
// the original's side though the document's is wider.
TEST_F(MovedSiegeZonesTest, AMovedMinimapTakesItsClicksWhereTheDocumentPutsThem)
{
    OpenTheCommandersMap(*this, false);
    const Client::CastleSiege::SiegePanelState& panel = Castle().siegePanel;
    EXPECT_FALSE(TakesTheMouse({600, 350}));
    EXPECT_TRUE(TakesTheMouse({400, 350}));
    Click({628, 283});
    Click({513, 295});
    EXPECT_EQ(panel.page, 1);
    EXPECT_EQ(panel.alpha, 1.0f);
    Click({428, 283});
    EXPECT_EQ(panel.page, 2);
    Click({313, 295});
    EXPECT_NE(panel.alpha, 1.0f);
    Click({501, 334});
    EXPECT_EQ(panel.selected, 0);
    Click({301, 334});
    Click({326, 334});
    EXPECT_EQ(panel.selected, 2);
    EXPECT_EQ(panel.command, 0);
    Click({441, 340});
    EXPECT_EQ(panel.command, 0) << "past the map's 128 units";
}

TEST_F(MovedSiegeZonesTest, AMovedSkillBarTakesTheMouseWhereTheDocumentPutsIt)
{
    for (const Client::Tests::SiegeState& state : Client::Tests::SiegeStates())
    {
        if (state.name == "a-mano-skill-bando-1-maestro")
            state.open(*this);
    }
    Run("drawn");
    // What the documents are shown, on its way to them.
    const Client::CastleSiege::SiegePorts* const real = Castle().siegePorts;
    ASSERT_NE(real, nullptr);
    std::string up;
    std::string down;
    bool help = false;
    Client::CastleSiege::SiegePorts seen;
    seen.show = [&](Client::CastleSiege::SiegeLayer layer, const Client::CastleSiege::SiegeViews& views)
    {
        if (layer == Client::CastleSiege::SiegeLayer::Skill)
        {
            up += views.skill->up == "apretada" ? "+" : "";
            down += views.skill->down == "apretada" ? "+" : "";
        }
        if (layer == Client::CastleSiege::SiegeLayer::SkillHelp)
            help = views.skill->help.shown;
        return real->show(layer, views);
    };
    Castle().siegePorts = &seen;
    Click({49, 9}, Canvas::Hud);
    Click({49, 23}, Canvas::Hud);
    EXPECT_EQ(up, "");
    EXPECT_EQ(down, "");
    Click({249, 109}, Canvas::Hud);
    EXPECT_NE(up, "");
    EXPECT_EQ(down, "");
    Click({249, 123}, Canvas::Hud);
    EXPECT_NE(down, "");
    MoveTo(10.5f, 35.5f);
    Run("over the old help");
    EXPECT_FALSE(help);
    // Under the moved bar: only its help's box reaches there.
    MoveTo(210.5f, 137.5f);
    Run("over the moved help");
    EXPECT_TRUE(help);
    Castle().siegePorts = real;
}
} // namespace
