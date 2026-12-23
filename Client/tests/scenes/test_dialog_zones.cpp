#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Hud/ModuleStates.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameUi.h"
#include "Items/UiItemDrawing.h"
#include "Input/InputState.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"
#include "Render/Pass3D.h"
#include "Render/CanvasTransform.h"
#include "Render/ModelBatch.h"
#include "Render/ModelVertex.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiContext.h"
#include "Ui/Widget.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"
#include "support/ScopedInterfaceScale.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The menu's and the notices' clicks come from their documents (dialogs family): season1's zones are the original's
// boxes, and a skin that moves a button (tests/gui/data/skins/movida: a notice's OK and a question's yes and no 20
// units to the right, the Esc menu's second row 10 lower) takes its light and its press with it.
namespace Client::GameGui
{
namespace
{
using Tests::DialogDocuments;
using Tests::DialogScene;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};
// A one-line generic OK, which closes without quitting the game.
constexpr std::int32_t NoticeId = 0x87;
// The trade's question, with a yes and a no.
constexpr std::int32_t TradeQuestionId = 0x78;

// 0x96, the warning with its item; where the item stands, and where the skin `movida` puts it.
constexpr std::int32_t ItemQuestionId = 0x96;
constexpr Ui::DialogItemBox OriginalItemBox{};
constexpr Ui::DialogItemBox MovedItemBox{.x = 255.0f, .y = 120.0f};
constexpr float FarPlane = 2000.0f;

void ExpectTheBox(const std::optional<Ui::DialogItemBox>& box, const Ui::DialogItemBox& expected)
{
    ASSERT_TRUE(box.has_value());
    EXPECT_EQ(box->x, expected.x);
    EXPECT_EQ(box->y, expected.y);
    EXPECT_EQ(box->width, expected.width);
    EXPECT_EQ(box->height, expected.height);
}

struct Zone
{
    std::string_view name;
    int index = -1;
    // The original's numbers as its mouse test writes them.
    Ui::Rect box{};
};

// One dialog and the zones its document holds, each with the original's numbers.
struct ZonesOfADialog
{
    std::string_view state;
    std::vector<Zone> zones;
};

std::vector<ZonesOfADialog> ZonesOfTheGroup()
{
    std::vector<Zone> menu;
    for (int row = 0; row < 5; ++row)
    {
        const int y = 60 + 30 * row;
        // The light's x is open on both sides of (0x103, 0x17c); the press's is [0x104, 0x17c).
        menu.push_back({.name = "fila", .index = row, .box = {.x = 0x103, .y = y, .width = 121, .height = 22}});
        menu.push_back({.name = "fila-clic", .index = row, .box = {.x = 0x104, .y = y, .width = 120, .height = 22}});
    }
    const std::vector<Zone> ok{{.name = "aceptar", .box = {.x = 0x11c, .y = 0x62, .width = 69, .height = 20}},
                               {.name = "aceptar-clic", .box = {.x = 0x11c, .y = 0x62, .width = 70, .height = 21}}};
    const std::vector<Zone> yesNo{{.name = "si", .box = {.x = 0xea, .y = 0x62, .width = 69, .height = 20}},
                                  {.name = "si-clic", .box = {.x = 0xea, .y = 0x62, .width = 70, .height = 21}},
                                  {.name = "no", .box = {.x = 0x14e, .y = 0x62, .width = 69, .height = 20}},
                                  {.name = "no-clic", .box = {.x = 0x14e, .y = 0x62, .width = 70, .height = 21}}};
    const std::vector<Zone> number{{.name = "si", .box = {.x = 0x143, .y = 0x62, .width = 39, .height = 20}},
                                   {.name = "si-clic", .box = {.x = 0x143, .y = 0x62, .width = 40, .height = 21}},
                                   {.name = "no", .box = {.x = 0x175, .y = 0x62, .width = 39, .height = 20}},
                                   {.name = "no-clic", .box = {.x = 0x175, .y = 0x62, .width = 40, .height = 21}}};
    return {{"menu-open", std::move(menu)},       {"ok-87", ok},
            {"party-invitation", yesNo},          {"trade-request", yesNo},
            {"number-7d-typed-caret-on", number}, {"number-95-typed-caret-on", number}};
}

class DialogZonesTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // The scene with nothing but `id` open, the mouse at (x, y) and a new batch.
    static void Open(DialogScene& scene, std::int32_t id, int x = 0, int y = 0)
    {
        scene.sprites.Begin(Xga);
        scene.mouse = {.x = x, .y = y};
        Ui::PushDialog(scene.world.Dialogs(), id);
    }

    static void Draw(DialogDocuments& windows, DialogScene& scene)
    {
        scene.sprites.Begin(windows.screen);
        windows.documents.list.ClearCommands();
        const auto drawn = windows.Draw(scene);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
    }

    // A step of the open dialog with a click waiting at (x, y). Whether the step took it.
    static bool Click(DialogScene& scene, const Ui::DialogPorts& ports, int x, int y)
    {
        const Input::InputState input;
        Ui::GameUiContext context{.world = scene.world, .random = scene.random, .input = input};
        context.mouseX = x;
        context.mouseY = y;
        scene.world.Mouse().pendingClick = true;
        Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
        states.dialogs = &ports;
        static_cast<void>(Hud::StepTheGameDialogs(context, states));
        const bool taken = !scene.world.Mouse().pendingClick;
        scene.world.Mouse().pendingClick = false;
        return taken;
    }

    void ExpectTheZonesOn(DialogDocuments& windows)
    {
        for (const ZonesOfADialog& dialog : ZonesOfTheGroup())
        {
            SCOPED_TRACE(std::format("{} on {} x {}", dialog.state, windows.screen.width, windows.screen.height));
            const auto state = std::ranges::find(Tests::DialogStates(), dialog.state, &Tests::DialogState::name);
            ASSERT_NE(state, Tests::DialogStates().end());
            DialogScene scene(m_data);
            scene.sprites.Begin(windows.screen);
            scene.Open(*state);
            Draw(windows, scene);
            for (const Zone& zone : dialog.zones)
            {
                const Ui::Rect found =
                    Ui::DialogZoneOr(&windows.ports, scene.world.Dialogs(), zone.name, zone.index, {});
                EXPECT_EQ(found.x, zone.box.x) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.y, zone.box.y) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.width, zone.box.width) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.height, zone.box.height) << zone.name << ' ' << zone.index;
            }
        }
    }

    // Keeps in `states` the buttons' states of each view shown from now on.
    static void ListenForTheStates(DialogDocuments& windows, std::vector<std::string>& states)
    {
        const auto shown = windows.ports.show;
        windows.ports.show = [&states, shown](const Ui::DialogView& view)
        {
            states.clear();
            for (const Ui::DialogButtonView& button : view.buttons)
                states.push_back(button.state);
            shown(view);
        };
    }

    Tables::GameData m_data;
};

TEST_F(DialogZonesTest, TheNoticeZonesAreTheOriginalsAtEverySize)
{
    for (const int percent : {100, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : {Xga, FullHd})
        {
            DialogDocuments windows(screen);
            ASSERT_TRUE(windows.Opened());
            ExpectTheZonesOn(windows);
        }
        DialogDocuments resized(Xga);
        ASSERT_TRUE(resized.Opened());
        resized.documents.host->Resize(Hd900);
        resized.screen = Hd900;
        ExpectTheZonesOn(resized);
    }
}

TEST_F(DialogZonesTest, AJustOpenedDialogClicksTheOriginalBox)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    DialogScene first(m_data);
    Open(first, NoticeId);
    // Before the first draw: the original OK, x 284..353.
    EXPECT_TRUE(Click(first, windows.ports, 290, 105));
    EXPECT_EQ(first.world.Dialogs().current, 0);

    DialogScene drawn(m_data);
    Open(drawn, NoticeId);
    Draw(windows, drawn);
    EXPECT_FALSE(Click(drawn, windows.ports, 290, 105));
    EXPECT_EQ(drawn.world.Dialogs().current, NoticeId);
    EXPECT_TRUE(Click(drawn, windows.ports, 360, 105));
    EXPECT_EQ(drawn.world.Dialogs().current, 0);
}

TEST_F(DialogZonesTest, ADialogReopenedWithTheSameIdStartsFromTheOriginalBoxes)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    Open(scene, NoticeId);
    Draw(windows, scene);
    ASSERT_FALSE(Click(scene, windows.ports, 290, 105));
    Ui::PushDialog(scene.world.Dialogs(), 0);
    Ui::PushDialog(scene.world.Dialogs(), NoticeId);

    EXPECT_TRUE(Click(scene, windows.ports, 290, 105));
    EXPECT_EQ(scene.world.Dialogs().current, 0);
}

TEST_F(DialogZonesTest, AMovedButtonMovesItsLight)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::string state;
    const auto shown = windows.ports.show;
    windows.ports.show = [&state, shown](const Ui::DialogView& view)
    {
        state = view.buttons.empty() ? std::string() : view.buttons.front().state;
        shown(view);
    };
    DialogScene scene(m_data);
    Open(scene, NoticeId, 360, 105);
    Draw(windows, scene);
    EXPECT_EQ(state, "normal") << "the first draw lights the original box";
    Draw(windows, scene);
    EXPECT_EQ(state, "encima");
    scene.mouse = {.x = 290, .y = 105};
    Draw(windows, scene);
    EXPECT_EQ(state, "normal");
}

TEST_F(DialogZonesTest, AMovedYesAndNoMoveTheirLight)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    DialogScene scene(m_data);
    Open(scene, TradeQuestionId, 320, 105);
    Draw(windows, scene);
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"encima", "normal"})) << "where only the moved yes lies";
    scene.mouse = {.x = 240, .y = 105};
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"normal", "normal"})) << "where only the original yes lay";
    scene.mouse = {.x = 420, .y = 105};
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"normal", "encima"})) << "where only the moved no lies";
    scene.mouse = {.x = 340, .y = 105};
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"normal", "normal"})) << "where only the original no lay";
}

TEST_F(DialogZonesTest, AMovedMenuRowMovesItsLight)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    DialogScene scene(m_data);
    Open(scene, Ui::EscapeMenuDialog, 320, 117);
    Draw(windows, scene);
    Draw(windows, scene);
    ASSERT_EQ(states.size(), 5u);
    EXPECT_EQ(states[1], "encima") << "where only the moved row lies";
    scene.mouse = {.x = 320, .y = 95};
    Draw(windows, scene);
    EXPECT_EQ(states, std::vector<std::string>(5, "normal")) << "where only the original row lay";
}

// The second row lies 10 units lower: a press in what only the original row covered is not taken, and one in what only
// the moved one covers is (the row asks the server for another, which this step has no way to send).
TEST_F(DialogZonesTest, AMovedMenuRowMovesItsClick)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    Open(scene, Ui::EscapeMenuDialog);
    Draw(windows, scene);

    EXPECT_FALSE(Click(scene, windows.ports, 320, 95));
    EXPECT_TRUE(Click(scene, windows.ports, 320, 117));
}

// Ui::DialogDocumentNames is the one list of the documents: the game leaves out what they draw and nothing else.
TEST_F(DialogZonesTest, TheGameLeavesOutExactlyWhatADocumentDraws)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    Ui::DialogLayer layer{};
    const auto shown = windows.ports.show;
    windows.ports.show = [&layer, shown](const Ui::DialogView& view)
    {
        layer = view.layer;
        shown(view);
    };
    for (const std::string_view name :
         {"menu-open", "ok-87", "message-2-rows", "question-a9-kind-0", "jewel-menu-unmix-hovered"})
    {
        SCOPED_TRACE(name);
        const auto state = std::ranges::find(Tests::DialogStates(), name, &Tests::DialogState::name);
        ASSERT_NE(state, Tests::DialogStates().end());
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        // The jewel mix fills no view yet: the port is not called for it.
        layer = Ui::DialogLayer::Mix;
        Draw(windows, scene);
        EXPECT_EQ(!windows.documents.list.Commands().empty(), Ui::HasADocument(layer));
        EXPECT_EQ(scene.sprites.Vertices().empty(), Ui::HasADocument(layer));
    }
}

// The game scene with the moved skin: its draws are what give the steps the documents' boxes.
class MovedDialogSceneTest : public Tests::GuiScene
{
protected:
    MovedDialogSceneTest() : Tests::GuiScene(Xga) {}

    std::string SkinName() const override
    {
        return "movida";
    }

    void Press(float x, float y)
    {
        static_cast<void>(Play({.gesture = Tests::Gesture::Left, .reference = {x, y}, .note = "press on the dialog"}));
    }
};

// The 3D item's vertices in the last frame drawn: its pass is the frame's last one.
std::vector<glm::vec3> ItemVerticesOf(const std::vector<Tests::FrameEvent>& events)
{
    const auto last =
        std::ranges::find(events.rbegin(), events.rend(), Tests::FrameEvent::Kind::Models, &Tests::FrameEvent::kind);
    std::vector<glm::vec3> vertices;
    if (last != events.rend())
    {
        for (const Render::ModelVertex& vertex : last->modelVertices)
            vertices.push_back(vertex.position);
    }
    return vertices;
}

// The item of 0x96 as a real frame draws it: the port answers the original's box until the document's first draw after
// the opening, then the moved zone, and the frame's item stands where the port says.
TEST_F(MovedDialogSceneTest, TheItemStandsInTheOriginalBoxUntilTheFirstDraw)
{
    Ui::PushDialog(m_world->Dialogs(), ItemQuestionId);
    Ui::DialogPorts& ports = m_world->States().dialogPorts;
    ASSERT_TRUE(ports.itemBox != nullptr);
    ExpectTheBox(ports.itemBox(), OriginalItemBox);
    Run("the question drawn");
    ExpectTheBox(ports.itemBox(), MovedItemBox);

    const std::vector<glm::vec3> inTheMovedZone = ItemVerticesOf(m_target.frames.back().events);
    ASSERT_FALSE(inTheMovedZone.empty());
    const auto moved = std::exchange(ports.itemBox, [] { return std::optional<Ui::DialogItemBox>(); });
    Run("the question with its item in the original box");
    ports.itemBox = moved;
    EXPECT_NE(ItemVerticesOf(m_target.frames.back().events), inTheMovedZone) << "the frame's item stage asks the port";

    Ui::PushDialog(m_world->Dialogs(), 0);
    Ui::PushDialog(m_world->Dialogs(), ItemQuestionId);
    ExpectTheBox(ports.itemBox(), OriginalItemBox);
    Run("the question drawn again");
    ExpectTheBox(ports.itemBox(), MovedItemBox);
    EXPECT_EQ(ItemVerticesOf(m_target.frames.back().events), inTheMovedZone);
}

TEST_F(DialogZonesTest, TheItemZoneIsTheOriginalsAtEveryPixel)
{
    const auto expectOn = [this](DialogDocuments& windows)
    {
        DialogScene scene(m_data);
        Open(scene, ItemQuestionId);
        Draw(windows, scene);
        ExpectTheBox(windows.windows->ItemBox(scene.world.Dialogs()), OriginalItemBox);
    };
    for (const int percent : {100, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : {Xga, FullHd})
        {
            SCOPED_TRACE(std::format("{} x {} at {} %", screen.width, screen.height, percent));
            DialogDocuments windows(screen);
            ASSERT_TRUE(windows.Opened());
            expectOn(windows);
        }
        DialogDocuments resized(Xga);
        ASSERT_TRUE(resized.Opened());
        resized.documents.host->Resize(Hd900);
        resized.screen = Hd900;
        SCOPED_TRACE(std::format("resized at {} %", percent));
        expectOn(resized);
    }
}

// The moved zone moves the 3D item: its triangles are those of the game's item in a box 10 right and 5 lower.
TEST_F(DialogZonesTest, AMovedItemZoneMovesTheThreeD)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    const auto state = std::ranges::find(Tests::DialogStates(), "item-96-kind-1", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    Ui::DialogPorts shifted;
    shifted.itemBox = [] { return std::optional(MovedItemBox); };
    const auto originsWith = [&](const Ui::DialogPorts* ports)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        Draw(windows, scene);
        Tests::DialogItemsRig rig;
        rig.models.Begin(Render::Pass3D{});
        Items::UiItemResources resources = rig.Resources(scene, scene.sprites.Screen());
        Ui::GameHudContext context = Tests::DialogContextOf(scene);
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        context.uiItems = &resources;
        const auto drawn = Hud::DrawTheDialogItem(context, scene.world.States().items, FarPlane, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        Items::CloseUiItemPass(resources);
        return rig.TriangleOrigins();
    };
    const auto original = originsWith(nullptr);
    ASSERT_FALSE(original.empty());
    const auto expected = originsWith(&shifted);
    ASSERT_NE(expected, original);
    // The documents' port, after the document's draw.
    EXPECT_EQ(originsWith(&windows.ports), expected);
}

TEST_F(MovedDialogSceneTest, TheSceneTakesThePressWhereTheSkinPutTheButton)
{
    Ui::PushDialog(m_world->Dialogs(), NoticeId);
    Run("the notice drawn");

    Press(290.0f, 105.0f);
    EXPECT_EQ(m_world->Dialogs().current, NoticeId);
    Press(360.0f, 105.0f);
    EXPECT_EQ(m_world->Dialogs().current, 0);
}
} // namespace
} // namespace Client::GameGui
