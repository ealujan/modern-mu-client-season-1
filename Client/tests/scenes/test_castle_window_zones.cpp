#include "CastleSiege/CastleSiegeState.h"
#include "CastleSiege/CastleWindowView.h"
#include "Input/Key.h"
#include "Kernel/WindowLayouts.h"
#include "Ui/GameUiState.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Ui/OldWindowBase.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/CastleScenes.h"
#include "support/EventMaps.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include <array>
#include <cstdint>

#include <cstddef>
#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <format>
#include <utility>
#include <vector>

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
    // The button down and up with no frame for the mouse alone, so that nothing is drawn before the press.
    void PressBeforeADraw(Client::Ui::Point point)
    {
        MoveTo(static_cast<float>(point.x) + 0.5f, static_cast<float>(point.y) + 0.5f, Client::Render::Canvas::Right);
        Button(Client::Input::MouseButton::Left, true);
        Run("down");
        Button(Client::Input::MouseButton::Left, false);
        Run("up");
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
    Open("registro-3-1-marcas");
    Run("drawn");
    EXPECT_EQ(Zone(CastleLayer::Registration, "boton", 0), (Rect{520, 199, 50, 18}));
    Open("registro-5-lista-3");
    Run("drawn");
    EXPECT_EQ(Zone(CastleLayer::Registration, "boton", 0), (Rect{520, 367, 50, 18}));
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
    EXPECT_EQ(Zone(CastleLayer::Hunt, "ventana", -1), (Rect{450, 0, 190, 433}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 8), (Rect{520, 228, 50, 18}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 9), (Rect{570, 183, 16, 16}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 10), (Rect{570, 203, 16, 16}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 11), (Rect{520, 329, 50, 18}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "casilla", -1), (Rect{485, 115, 9, 9}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "casilla-clic", -1), (Rect{470, 115, 150, 24}));
    EXPECT_EQ(Zone(CastleLayer::Hunt, "cerrar", -1), (Rect{475, 395, 24, 24}));
    // The button outside the administrator's mode: each one's own place.
    for (const auto& [state, top] : {std::pair{"caza-1-con-zen", 95}, {"caza-1-cerrada", 105}, {"caza-2", 105}})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        Run("drawn");
        EXPECT_EQ(Zone(CastleLayer::Hunt, "boton", 11), (Rect{520, top, 50, 18}));
    }
}

// A button that movida moves: its state, its number and layer, the original's box and the skin's. A disabled one takes
// no click.
struct MovedButton
{
    std::string_view state;
    Client::CastleSiege::CastleLayer layer;
    Client::CastleSiege::CastleButtonId id;
    Rect original;
    Rect moved;
    bool clickable = true;
};

class MovedCastleZonesTest : public CastleZonesTest
{
protected:
    std::string SkinName() const override
    {
        return "movida";
    }

    void Wheel(int x)
    {
        Client::Tests::ScenePress press{.gesture = Client::Tests::Gesture::Wheel,
                                        .canvas = Client::Render::Canvas::Right,
                                        .reference = {static_cast<float>(x), 250.0f},
                                        .note = {}};
        press.notches = -2.0f;
        static_cast<void>(Play(press));
    }

    [[nodiscard]] const Client::Ui::OldButton& Held(Client::CastleSiege::CastleButtonId id)
    {
        using Client::CastleSiege::CastleButtonId;
        switch (id)
        {
        case CastleButtonId::HuntCommit:
            return Castle().huntZone.commit;
        case CastleButtonId::HuntPlus:
            return Castle().huntZone.plus;
        case CastleButtonId::HuntMinus:
            return Castle().huntZone.minus;
        case CastleButtonId::HuntEnter:
            return Castle().huntZone.enter;
        case CastleButtonId::NpcAct:
            return Castle().senior.buttons[0];
        case CastleButtonId::ApplyTaxes:
            return Castle().senior.buttons[4];
        default:
            return Castle().registration.button;
        }
    }

    // Whether a click on the middle of `box` sends a packet, edits the price or opens a dialog.
    [[nodiscard]] bool ClickDoes(const Rect& box)
    {
        const auto fee = Castle().huntZone.editedFee;
        const auto dialog = MutableWorld().Panels().delegated.panelDialog.lineCount;
        const std::vector<std::string> frames =
            Play({.gesture = Client::Tests::Gesture::Left,
                  .canvas = Client::Render::Canvas::Right,
                  .reference = {static_cast<float>(box.x + box.width / 2), static_cast<float>(box.y + box.height / 2)},
                  .note = "click"});
        const bool sent =
            !std::ranges::all_of(frames, [](const std::string& line) { return line.ends_with(" | sent -"); });
        return sent || Castle().huntZone.editedFee != fee ||
               MutableWorld().Panels().delegated.panelDialog.lineCount != dialog;
    }

    void ExpectTheButtonMoved(const MovedButton& button)
    {
        Clear();
        Open(button.state);
        Run("drawn");
        if (button.state.starts_with("registro-5-lista"))
        {
            // The skin's third tab is clicked 40 units up.
            Click({600, 59});
            Run("drawn");
        }
        EXPECT_EQ(Zone(button.layer, "boton", static_cast<int>(button.id)), button.moved);
        const Client::Ui::OldButton& held = Held(button.id);
        EXPECT_EQ((Rect{held.base.x, held.base.y, held.base.width, held.base.height}), button.moved);
        if (!button.clickable)
            return;
        EXPECT_FALSE(ClickDoes(button.original));
        EXPECT_TRUE(ClickDoes(button.moved));
    }
};

TEST_F(MovedCastleZonesTest, EachMovedButtonMovesItsClick)
{
    using Client::CastleSiege::CastleButtonId;
    using Client::CastleSiege::CastleLayer;
    constexpr auto Registration = CastleLayer::Registration;
    constexpr auto Hunt = CastleLayer::Hunt;
    const std::vector<MovedButton> buttons{
        {"registro-1-registrar", Registration, CastleButtonId::Register, {520, 115, 50, 18}, {520, 145, 50, 18}},
        {"registro-3-1-marcas", Registration, CastleButtonId::Register, {520, 199, 50, 18}, {520, 229, 50, 18}},
        {"registro-5-lista-3", Registration, CastleButtonId::Register, {520, 367, 50, 18}, {520, 337, 50, 18}, false},
        {"caza-3", Hunt, CastleButtonId::HuntCommit, {520, 228, 50, 18}, {520, 258, 50, 18}},
        {"caza-3", Hunt, CastleButtonId::HuntPlus, {570, 183, 16, 16}, {540, 183, 16, 16}},
        {"caza-3", Hunt, CastleButtonId::HuntMinus, {570, 203, 16, 16}, {600, 203, 16, 16}},
        {"caza-3", Hunt, CastleButtonId::HuntEnter, {520, 329, 50, 18}, {460, 359, 50, 18}},
        {"caza-1-con-zen", Hunt, CastleButtonId::HuntEnter, {520, 95, 50, 18}, {460, 125, 50, 18}},
        {"caza-1-cerrada", Hunt, CastleButtonId::HuntEnter, {520, 105, 50, 18}, {460, 105, 50, 18}, false},
        {"caza-2", Hunt, CastleButtonId::HuntEnter, {520, 105, 50, 18}, {460, 105, 50, 18}},
        {"senior-puerta-1", CastleLayer::Senior, CastleButtonId::NpcAct, {520, 281, 49, 16}, {490, 281, 49, 16}},
        {"senior-impuestos-1",
         CastleLayer::Senior,
         CastleButtonId::ApplyTaxes,
         {520, 181, 49, 16},
         {520, 201, 49, 16}}};
    for (const MovedButton& button : buttons)
    {
        SCOPED_TRACE(std::format("{} boton {}", button.state, static_cast<int>(button.id)));
        ExpectTheButtonMoved(button);
    }
}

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

// The list hangs from its bottom: moved 20 units left and 30 down, its bar and its rows go with it.
TEST_F(MovedCastleZonesTest, AMovedListMovesItsBarItsRowsAndItsWheel)
{
    for (const std::string_view state : {"registro-1-lista-40", "registro-5-lista-40"})
    {
        SCOPED_TRACE(state);
        Clear();
        Open(state);
        Run("drawn");
        // The skin's third tab is clicked 40 units up, so the state's own click missed it.
        ASSERT_EQ(Castle().registration.tab, 0);
        Click({600, 59});
        Run("drawn");
        ASSERT_EQ(Castle().registration.tab, 2);
        auto& registration = Castle().registration;
        auto& list = state == "registro-1-lista-40" ? registration.siegeGuildList : registration.registeredGuildList;
        EXPECT_EQ((Rect{list.base.x, list.base.y, list.base.width, list.base.height}), (Rect{450, 390, 157, 235}));
        // The bar, under the arrow at the list's new top.
        EXPECT_EQ(list.barTop, 167.0f);
        // The original's top row is above the moved list, whose bottom row takes the click.
        const auto chosen = list.selection;
        Click({480, 130});
        EXPECT_EQ(list.selection, chosen);
        Click({480, 383});
        EXPECT_EQ(list.selection, list.scroll + 1);
        const auto first = list.scroll;
        // The original's place beyond the moved list's right edge.
        Wheel(624);
        EXPECT_EQ(list.scroll, first);
        Wheel(455);
        EXPECT_NE(list.scroll, first);
    }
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
    // Opened again by its packet alone: a state's opener would clear the zones itself.
    Packet(Client::Tests::Packets::CastleState({.state = 1, .ownerGuild = "Teros", .ownerMaster = "Ceibo"}));
    ASSERT_EQ(Castle().registration.tab, 0);
    ASSERT_FALSE(Zone(CastleLayer::Registration, "solapa-clic", 2).has_value());
    // The original's third tab, pressed before the first drawing.
    PressBeforeADraw({600, 99});
    EXPECT_EQ(Castle().registration.tab, 2);
}

// The buttons answer where the last draw left them, as the original's do; the boxes read from the zones do not.
TEST_F(MovedCastleZonesTest, AJustOpenedHuntingGroundUsesTheOriginalsCloseBox)
{
    using Client::CastleSiege::CastleLayer;
    Open("caza-3");
    Run("drawn");
    ASSERT_EQ(Zone(CastleLayer::Hunt, "cerrar", -1), (Rect{520, 395, 24, 24}));
    Click({532, 407});
    ASSERT_EQ(MutableWorld().Panels().delegated.secondCastleSiege, 0);
    EXPECT_FALSE(Zone(CastleLayer::Hunt, "cerrar", -1).has_value());
    Packet(Client::Tests::Packets::HuntZone(3, true, 50000, 300000, 10000));
    ASSERT_EQ(MutableWorld().Panels().delegated.secondCastleSiege, 1);
    // The original's close button, pressed before the first drawing.
    PressBeforeADraw({487, 407});
    EXPECT_EQ(MutableWorld().Panels().delegated.secondCastleSiege, 0);
}
// Season1's zones are the original's boxes, and drawing writes neither the craft's layout nor the NPC corner.
TEST_F(CastleZonesTest, SeniorsZonesAreTheOriginalsBoxes)
{
    constexpr auto Senior = Client::CastleSiege::CastleLayer::Senior;
    Open("senior-puerta-1");
    Run("drawn");
    EXPECT_EQ(Zone(Senior, "ventana", -1), (Rect{450, 0, 190, 433}));
    EXPECT_EQ(Zone(Senior, "solapa-clic", 0), (Rect{465, 50, 40, 16}));
    EXPECT_EQ(Zone(Senior, "solapa-clic", 3), (Rect{585, 50, 40, 16}));
    EXPECT_EQ(Zone(Senior, "solapa", 0), (Rect{465, 48, 40, 18}));
    EXPECT_EQ(Zone(Senior, "plano-clic", -1), (Rect{465, 87, 160, 165}));
    EXPECT_EQ(Zone(Senior, "puerta", 0), (Rect{532, 118, 24, 24}));
    EXPECT_EQ(Zone(Senior, "puerta-clic", 0), (Rect{532, 122, 24, 24}));
    EXPECT_EQ(Zone(Senior, "puerta-clic", 5), (Rect{566, 222, 24, 24}));
    EXPECT_EQ(Zone(Senior, "boton", 1), (Rect{520, 281, 49, 16}));
    EXPECT_EQ(Zone(Senior, "boton", 3), (Rect{565, 363, 49, 16}));
    EXPECT_EQ(Zone(Senior, "cerrar", -1), (Rect{475, 395, 24, 24}));
    Open("senior-estatua-1");
    Run("drawn");
    EXPECT_EQ(Zone(Senior, "estatua-clic", 0), (Rect{532, 107, 24, 24}));
    EXPECT_EQ(Zone(Senior, "estatua-clic", 3), (Rect{550, 197, 24, 24}));
    Open("senior-impuestos-1");
    Run("drawn");
    EXPECT_EQ(Zone(Senior, "flecha", 0), (Rect{607, 87, 13, 13}));
    EXPECT_EQ(Zone(Senior, "flecha", 3), (Rect{607, 124, 13, 13}));
    EXPECT_EQ(Zone(Senior, "boton", 5), (Rect{520, 181, 49, 16}));
    EXPECT_EQ(Zone(Senior, "boton", 6), (Rect{520, 321, 49, 16}));
    Clear();
    Open("senior-mezcla");
    // A value of the test's: a draw that wrote the corner in every frame would put the original's back.
    MutableWorld().GameUi().npcWindowX = 1234;
    Run("drawn");
    EXPECT_EQ(Zone(Senior, "ventana", -1), (Rect{257, 0, 190, 433}));
    EXPECT_EQ(Zone(Senior, "grilla", -1), (Rect{272, 112, 160, 80}));
    EXPECT_EQ(Zone(Senior, "boton", 7), (Rect{327, 281, 49, 16}));
    EXPECT_EQ(MutableWorld().GameUi().npcLayouts.castleCraft, Client::Kernel::CastleCraftLayout{});
    EXPECT_EQ(MutableWorld().GameUi().npcWindowX, 1234);
}

TEST_F(CastleZonesTest, TheCraftTabMovesTheWindowAndItsZones)
{
    constexpr auto Senior = Client::CastleSiege::CastleLayer::Senior;
    Open("senior-puerta-1");
    Run("drawn");
    ASSERT_EQ(Zone(Senior, "ventana", -1), (Rect{450, 0, 190, 433}));
    Click({605, 58});
    EXPECT_EQ(Castle().senior.x, 257);
    EXPECT_EQ(Zone(Senior, "ventana", -1), (Rect{257, 0, 190, 433}));
    EXPECT_EQ(MutableWorld().GameUi().npcWindowX, 0x104);
    EXPECT_EQ(MutableWorld().GameUi().npcWindowY, 0);
}

TEST_F(MovedCastleZonesTest, AMovedArrowMovesItsClickInTheFill)
{
    Open("senior-impuestos-1");
    Run("drawn");
    auto& data = Castle().data;
    Click({613, 93});
    EXPECT_EQ(data.U32(Client::CastleSiege::ChaosTaxAt), 1u);
    Click({593, 93});
    EXPECT_EQ(data.U32(Client::CastleSiege::ChaosTaxAt), 2u);
}

TEST_F(MovedCastleZonesTest, AMovedGateMovesItsArtAndItsClickKeepsTheirGap)
{
    constexpr auto Senior = Client::CastleSiege::CastleLayer::Senior;
    Open("senior-puerta-2");
    Run("drawn");
    EXPECT_EQ(Zone(Senior, "puerta", 0), (Rect{552, 128, 24, 24}));
    EXPECT_EQ(Zone(Senior, "puerta-clic", 0), (Rect{552, 132, 24, 24}));
    auto& data = Castle().data;
    ASSERT_EQ(data.U32(Client::CastleSiege::SelectedGateAt), 1u);
    Click({540, 126});
    EXPECT_EQ(data.U32(Client::CastleSiege::SelectedGateAt), 1u);
    Click({564, 150});
    EXPECT_EQ(data.U32(Client::CastleSiege::SelectedGateAt), 0u);
}

// The craft's window is the art's moved 3 units right, its grid 2 above the cells: the layout and the drop (where the
// items stand is ShopGridRecordingTest.TheCastleCraftsItemsFollowItsLayout).
TEST_F(MovedCastleZonesTest, TheCraftGridsArtAndItemsMoveTogetherAndKeepTheirGap)
{
    using Client::CastleSiege::CastleLayer;
    Open("senior-puerta-1");
    Client::Tests::PutInventoryItem(MutableWorld(), 0, 0x1c15);
    Run("drawn");
    Click({605, 18});
    ASSERT_EQ(Castle().senior.x, 257);
    EXPECT_EQ(Zone(CastleLayer::Senior, "ventana", -1), (Rect{237, 0, 190, 433}));
    EXPECT_EQ(Zone(CastleLayer::Senior, "grilla", -1), (Rect{272, 132, 160, 80}));
    const auto& craft = MutableWorld().GameUi().npcLayouts.castleCraft;
    EXPECT_EQ(craft.window, (Client::Kernel::LayoutBox{240, 0, 190, 433}));
    EXPECT_EQ(craft.grid, (Client::Kernel::LayoutBox{35, 130, 160, 80}));
    // The window moved since the last draw: the corner follows it.
    EXPECT_EQ(MutableWorld().GameUi().npcWindowX, 240);
    Click({475, 210});
    ASSERT_GT(MutableWorld().Cursor().count, 0);
    // The second row's first cell of the moved grid: the third row's of the original's.
    const auto frames = Play({.gesture = Client::Tests::Gesture::Left,
                              .canvas = Client::Render::Canvas::Right,
                              .reference = {285.0f, 155.0f},
                              .note = "drop"});
    EXPECT_TRUE(
        std::ranges::any_of(frames, [](const std::string& line)
                            { return line.find(" | sent c10e24") != std::string::npos && line.ends_with("0308"); }));
}

// The same cell under the mouse is the one the tooltip looks at.
TEST_F(MovedCastleZonesTest, TheCraftGridsHoverFollowsTheArt)
{
    Open("senior-puerta-1");
    Client::Tests::PutInventoryItem(MutableWorld(), 0, 0x1c15);
    Run("drawn");
    Click({605, 18});
    MutableWorld().NpcGrids().chaosBox[8] = MutableWorld().Inventory().cells[0];
    static_cast<void>(Play({.gesture = Client::Tests::Gesture::Hover,
                            .canvas = Client::Render::Canvas::Right,
                            .reference = {285.0f, 155.0f},
                            .note = "hover"}));
    const auto& hovered = MutableWorld().GameUi().hoveredItem;
    EXPECT_EQ(hovered.place, Client::Ui::HoveredItem::Place::ChaosBoxCell);
    EXPECT_EQ(hovered.index, 8);
}

TEST_F(MovedCastleZonesTest, AJustOpenedSeniorUsesTheOriginalsBoxes)
{
    constexpr auto Senior = Client::CastleSiege::CastleLayer::Senior;
    Open("senior-puerta-1");
    Run("drawn");
    ASSERT_EQ(Zone(Senior, "cerrar", -1), (Rect{505, 395, 24, 24}));
    Click({517, 407});
    ASSERT_EQ(MutableWorld().Panels().delegated.castleSiegeList, 0);
    EXPECT_FALSE(Zone(Senior, "cerrar", -1).has_value());
    EXPECT_EQ(MutableWorld().GameUi().npcLayouts.castleCraft, Client::Kernel::CastleCraftLayout{});
    constexpr std::array<std::uint8_t, 1> ClosesWithChaos{1};
    Packet(Client::Tests::Packets::NpcTalk(12, ClosesWithChaos));
    ASSERT_EQ(MutableWorld().Panels().delegated.castleSiegeList, 1);
    ASSERT_FALSE(Zone(Senior, "cerrar", -1).has_value());
    // The original's close button, pressed before the first drawing.
    PressBeforeADraw({487, 407});
    EXPECT_EQ(MutableWorld().Panels().delegated.castleSiegeList, 0);
}
} // namespace
