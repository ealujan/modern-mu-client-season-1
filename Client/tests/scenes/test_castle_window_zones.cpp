#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/CastleScenes.h"
#include "support/GuiScenes.h"

#include <cstddef>
#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>

// The castle windows' clicks, list and wheel follow their documents' zones (events Task 9).
namespace
{
using Client::Ui::Rect;

class CastleZonesTest : public Client::Tests::CastleScene
{
protected:
    [[nodiscard]] Client::CastleSiege::CastleSiegeState& Castle()
    {
        return MutableWorld().States().castleSiege;
    }
    void Open(std::string_view name)
    {
        for (const Client::Tests::CastleState& state : Client::Tests::CastleStates())
        {
            if (state.name == name)
            {
                state.open(*this);
                MutableWorld().Mouse().pendingClick = false;
                return;
            }
        }
        FAIL() << "no state " << name;
    }
    [[nodiscard]] std::optional<Rect> Zone(Client::CastleSiege::CastleLayer layer, std::string_view name, int index)
    {
        return Castle().windowZones.at(static_cast<std::size_t>(layer))(name, index);
    }
};

// Season1's zones are the original's boxes.
TEST_F(CastleZonesTest, TheRegistrationsZonesAreTheOriginalsBoxes)
{
    using Client::CastleSiege::CastleLayer;
    Open("registro-1-registrar");
    Run("drawn");
    EXPECT_EQ(Zone(CastleLayer::Registration, "ventana", -1), (Rect{450, 0, 190, 433}));
    EXPECT_EQ(Zone(CastleLayer::Registration, "solapa-clic", 0), (Rect{465, 91, 54, 16}));
    EXPECT_EQ(Zone(CastleLayer::Registration, "solapa-clic", 2), (Rect{573, 91, 54, 16}));
    EXPECT_EQ(Zone(CastleLayer::Registration, "solapa", 1), (Rect{519, 88, 54, 18}));
    EXPECT_EQ(Zone(CastleLayer::Registration, "boton", 0), (Rect{520, 115, 50, 18}));
    EXPECT_EQ(Zone(CastleLayer::Registration, "cerrar", -1), (Rect{475, 395, 24, 24}));
}

TEST_F(CastleZonesTest, TheGuildListsZoneIsTheOriginalsBox)
{
    Open("registro-5-lista-40");
    Run("drawn");
    EXPECT_EQ(Zone(Client::CastleSiege::CastleLayer::Registration, "lista", -1), (Rect{470, 125, 157, 235}));
}

TEST_F(CastleZonesTest, TheHuntingGroundsZonesAreTheOriginalsBoxes)
{
    using Client::CastleSiege::CastleLayer;
    Open("caza-3");
    Run("drawn");
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 8), (Rect{520, 228, 50, 18}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 9), (Rect{570, 183, 16, 16}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 10), (Rect{570, 203, 16, 16}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 11), (Rect{520, 329, 50, 18}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "casilla", -1), (Rect{485, 115, 9, 9}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "casilla-clic", -1), (Rect{470, 115, 150, 24}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "cerrar", -1), (Rect{475, 395, 24, 24}));
}

class MovedCastleZonesTest : public CastleZonesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }
};

TEST_F(MovedCastleZonesTest, AMovedButtonMovesItsClickAFrameLater)
{
    Open("registro-1-registrar");
    Run("drawn");
    EXPECT_EQ(Castle().registration.button.base.y, 145);
    Click({545, 124});
    EXPECT_EQ(MutableWorld().Panels().delegated.panelDialog.lineCount, 0);
    Click({545, 154});
    EXPECT_GT(MutableWorld().Panels().delegated.panelDialog.lineCount, 0);
}

TEST_F(MovedCastleZonesTest, AMovedListMovesItsRowsAndItsWheel)
{
    Open("registro-5-lista-40");
    Run("drawn");
    // The skin's third tab is clicked 40 units up, so the state's own click missed it.
    ASSERT_EQ(Castle().registration.tab, 0);
    Click({600, 59});
    Run("drawn");
    ASSERT_EQ(Castle().registration.tab, 2);
    auto& list = Castle().registration.registeredGuildList;
    EXPECT_EQ(list.base.x, 450);
    const auto first = list.scroll;
    const auto wheel = [this](int x)
    {
        Client::Tests::ScenePress press{.gesture = Client::Tests::Gesture::Wheel,
                                        .canvas = Client::Render::Canvas::Right,
                                        .reference = {static_cast<float>(x), 250.0f},
                                        .note = {}};
        press.notches = -2.0f;
        static_cast<void>(Play(press));
    };
    // The original's place beyond the moved list's right edge.
    wheel(624);
    EXPECT_EQ(list.scroll, first);
    wheel(455);
    EXPECT_NE(list.scroll, first);
}

// A window opened again has not been laid out since: the original's boxes until it is drawn.
TEST_F(MovedCastleZonesTest, AJustOpenedRegistrationUsesTheOriginalsTabBoxes)
{
    using Client::CastleSiege::CastleLayer;
    Open("registro-1-estado");
    Run("drawn");
    ASSERT_EQ(Zone(CastleLayer::Registration, "solapa-clic", 2), (Rect{573, 51, 54, 16}));
    Click({487, 407});
    ASSERT_EQ(MutableWorld().Panels().delegated.castleSiege, 0);
    EXPECT_FALSE(Zone(CastleLayer::Registration, "solapa-clic", 2).has_value());
}
} // namespace
