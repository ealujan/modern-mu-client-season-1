#include "Ui/OldWindowBase.h"
#include "Kernel/ActorState.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "support/DialogPresses.h"
#include "support/DialogPressScripts.h"
#include "Session/RuntimeStates.h"
#include "Ui/PanelRegistry.h"
#include "Ui/PanelDialog.h"
#include "Ui/OldWindowRuntime.h"
#include "Hud/GameHud.h"
#include "Hud/GameMoveWindow.h"
#include "Hud/MoveWindowView.h"
#include "Guild/GuildDrawing.h"
#include "Guild/GuildState.h"
#include "Gui/SkinFiles.h"
#include "Render/GuiDrawList.h"
#include "Hud/ModuleStates.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/GameUi.h"
#include "Items/UiItemDrawing.h"
#include "Input/InputState.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/ItemCode.h"
#include "Kernel/ItemState.h"
#include "Kernel/WorldState.h"
#include "PersonalShop/PersonalShopWindow.h"
#include "Items/ItemsState.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Social/SocialState.h"
#include "Tables/DialogTable.h"
#include "Tables/TablesState.h"
#include "Ui/GameDialogs.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"
#include "Render/Pass3D.h"
#include "Render/ReferenceScreen.h"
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

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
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
constexpr std::int32_t PartyInviteId = 0x77;

// 0x96, the warning with its item; where the item stands, and where the skin `movida` puts it.
constexpr std::int32_t ItemQuestionId = 0x96;
constexpr Ui::DialogItemBox OriginalItemBox{};
constexpr Ui::DialogItemBox MovedItemBox{.x = 255.0f, .y = 120.0f};
constexpr float FarPlane = 2000.0f;
// The zones of every recorded state of the boxes and the questions.
constexpr std::size_t BoxAndQuestionZones = 316;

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

    // The zones of a box's or a question's dialog, with the numbers of the original's mouse tests over the rectangles
    // its opener wrote.
    static std::vector<Zone> ZonesOfTheBoxOrQuestion(DialogScene& scene, Core::PixelSize screen)
    {
        const std::int32_t id = scene.world.Dialogs().current;
        const Ui::DialogBoxState& box = scene.world.DialogBox();
        if (id == 0x91)
            return {{.name = "aceptar", .box = {.x = 0xff, .y = 0xa0, .width = 0x34, .height = 0x10}},
                    {.name = "cancelar", .box = {.x = 0x14a, .y = 0xa0, .width = 0x34, .height = 0x10}}};
        if (id == 0x9c)
            return ZonesOfTheConfirmBox(scene, screen);
        std::vector<Zone> zones;
        const bool isBox = id == 0x8a || id == 0x8b || id == 0x8c || id == 0x8d || id == 0x97 || id == 0x9b;
        const int top = isBox ? 0x3c : (id == 0xa3 ? 0xd2 : 0x64);
        for (int index = 0; index < 2; ++index)
        {
            const Ui::DialogButton& button = box.buttons[static_cast<std::size_t>(index)];
            if (isBox ? button.state > 0 : (button.state >= 1 && button.state <= 4))
                zones.push_back(
                    {.name = "boton",
                     .index = index,
                     .box = {
                         .x = button.x + 0xd5, .y = button.y + top, .width = button.width, .height = button.height}});
        }
        if (id == 0xa8)
            zones.push_back({.name = "boton",
                             .index = 2,
                             .box = {.x = box.thirdButton.x + 0xd5,
                                     .y = box.thirdButton.y + top,
                                     .width = box.thirdButton.width,
                                     .height = box.thirdButton.height}});
        if (id == 0x8c)
        {
            zones.push_back({.name = "flecha", .index = 0, .box = {.x = 0xf8, .y = 0xc9, .width = 17, .height = 22}});
            zones.push_back({.name = "flecha", .index = 1, .box = {.x = 0x178, .y = 0xc9, .width = 17, .height = 22}});
            zones.push_back(
                {.name = "flecha-clic", .index = 0, .box = {.x = 0xf9, .y = 0xca, .width = 15, .height = 20}});
            zones.push_back(
                {.name = "flecha-clic", .index = 1, .box = {.x = 0x179, .y = 0xca, .width = 15, .height = 20}});
        }
        if (id == 0x8d)
        {
            // 0x632472..0x6324a6: the text's top, no higher than 0x46, and the answers below its lines.
            const int textTop = std::max(((7 - box.answerCount - box.lineCount) * 18) / 2 + 0x4c, 0x46);
            const int answersTop = textTop + box.lineCount * 18;
            for (int answer = 0; answer < box.answerCount; ++answer)
                zones.push_back(
                    {.name = "respuesta",
                     .index = answer,
                     .box = {.x = 0x13f - 0x6a, .y = answersTop + 18 * answer, .width = 0xd4, .height = 18}});
        }
        return zones;
    }

    // 0x9c: the yes and the no, or the only yes, from h + 140 to h + 156, h the lines times the font's step and 2.
    static std::vector<Zone> ZonesOfTheConfirmBox(DialogScene& scene, Core::PixelSize screen)
    {
        const Social::ConfirmBoxState& confirm = scene.world.States().social.confirmBox;
        const int height =
            (Render::Text::FontStepFor(Render::ScreenLayout::For(screen)) + 2) * static_cast<int>(confirm.lines.size());
        const auto button = [height](int index, int left) {
            return Zone{
                .name = "boton", .index = index, .box = {.x = left, .y = height + 140, .width = 52, .height = 16}};
        };
        if (confirm.type == 2)
            return {button(0, 0xff), button(1, 0x14a)};
        if (confirm.type == 1)
            return {button(0, 0x127)};
        return {};
    }

    // Every state of the boxes and the questions, drawn by the documents: each zone is the original's box. The number
    // of zones checked.
    std::size_t ExpectTheBoxAndQuestionZonesOn(DialogDocuments& windows)
    {
        std::size_t checked = 0;
        for (const Tests::DialogState* state : Tests::BoxAndQuestionDocumentStates(m_data))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, windows.screen.width, windows.screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(windows.screen);
            scene.Open(*state);
            Draw(windows, scene);
            for (const Zone& zone : ZonesOfTheBoxOrQuestion(scene, windows.screen))
            {
                const Ui::Rect found =
                    Ui::DialogZoneOr(&windows.ports, scene.world.Dialogs(), zone.name, zone.index, {});
                EXPECT_EQ(found.x, zone.box.x) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.y, zone.box.y) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.width, zone.box.width) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.height, zone.box.height) << zone.name << ' ' << zone.index;
                ++checked;
            }
        }
        return checked;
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
    bool Click(DialogScene& scene, const Ui::DialogPorts& ports, int x, int y,
               Core::PixelSize screen = Render::ReferenceScreen)
    {
        const Input::InputState input;
        Ui::GameUiContext context{.world = scene.world, .random = scene.random, .input = input};
        context.texts = &*m_data.text;
        context.mouseX = x;
        context.mouseY = y;
        context.screen = screen;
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

// 0x96 as its opener leaves it (what the packet of an item runs).
void OpenTheItemQuestion(DialogScene& scene, const Tables::GameData& data)
{
    Kernel::ItemState& item = scene.world.States().items.dialogItem;
    item.id = 0x1a0f;
    item.scalar1Low = 0;
    const auto opened = Ui::OpenTextDialog(scene.world.DialogBox(), scene.world.Dialogs(), &*data.text, 1, 0x76e,
                                           ItemQuestionId, &item);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
}

TEST_F(DialogZonesTest, TheBoxAndQuestionZonesAreTheOriginalsAtEveryPixel)
{
    for (const int percent : {100, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : {Xga, FullHd})
        {
            DialogDocuments windows(screen);
            ASSERT_TRUE(windows.Opened());
            EXPECT_EQ(ExpectTheBoxAndQuestionZonesOn(windows), BoxAndQuestionZones);
        }
        DialogDocuments resized(Xga);
        ASSERT_TRUE(resized.Opened());
        resized.documents.host->Resize(Hd900);
        resized.screen = Hd900;
        EXPECT_EQ(ExpectTheBoxAndQuestionZonesOn(resized), BoxAndQuestionZones);
    }
}

// The skin's right arrow lies 10 units lower: the fill spends the click there, and not where only the original lay.
TEST_F(DialogZonesTest, TheArrowSpendsTheClickInItsArtZone)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::string arrow;
    const auto shown = windows.ports.show;
    windows.ports.show = [&arrow, shown](const Ui::DialogView& view)
    {
        arrow = view.arrows[1].state;
        shown(view);
    };
    const auto state = std::ranges::find(Tests::DialogStates(), "paged-middle", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Draw(windows, scene);

    scene.mouse = {.x = 384, .y = 205};
    scene.world.Mouse().pendingClick = true;
    Draw(windows, scene);
    EXPECT_EQ(arrow, "normal");
    EXPECT_TRUE(scene.world.Mouse().pendingClick);
    scene.mouse = {.x = 384, .y = 228};
    Draw(windows, scene);
    EXPECT_EQ(arrow, "apretada");
    EXPECT_FALSE(scene.world.Mouse().pendingClick);
}

TEST_F(DialogZonesTest, AJustOpenedQuestionClicksTheOriginalBox)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    DialogScene first(m_data);
    OpenTheItemQuestion(first, m_data);
    const Ui::DialogButton yes = first.world.DialogBox().buttons[0];
    // Only the original yes holds the first point, only the moved one (10 lower) the second.
    const int x = yes.x + 0xd5 + 5;
    const int original = yes.y + 0x64 + 3;
    const int moved = yes.y + 0x64 + yes.height + 5;
    static_cast<void>(Click(first, windows.ports, x, original));
    EXPECT_EQ(first.world.Dialogs().current, 0xa8);

    DialogScene drawn(m_data);
    OpenTheItemQuestion(drawn, m_data);
    Draw(windows, drawn);
    static_cast<void>(Click(drawn, windows.ports, x, original));
    EXPECT_EQ(drawn.world.Dialogs().current, ItemQuestionId);
    static_cast<void>(Click(drawn, windows.ports, x, moved));
    EXPECT_EQ(drawn.world.Dialogs().current, 0xa8);
}

// A queued dialog's opener rewrites the open one's buttons: until the next draw the original's box answers, at the new
// place.
TEST_F(DialogZonesTest, ARewrittenButtonIsClickedWhereItNowIsBeforeTheNextDraw)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    Ui::OpenMessageBox(scene.world.DialogBox(), scene.world.Dialogs(), "aviso");
    Draw(windows, scene);
    const Ui::DialogButton drawn = scene.world.DialogBox().buttons[0];
    const std::array<std::string_view, 1> texts{"en espera"};
    const auto queued = Ui::OpenTheChaosCastleDialog(scene.world.DialogBox(), scene.world.Dialogs(), texts);
    ASSERT_TRUE(queued.HasValue()) << queued.Error();
    ASSERT_EQ(scene.world.Dialogs().current, Ui::MessageBoxDialog);
    const Ui::DialogButton written = scene.world.DialogBox().buttons[0];
    ASSERT_NE(written.y, drawn.y);

    // Only the box drawn holds the first point, only the one written the second.
    static_cast<void>(Click(scene, windows.ports, drawn.x + 0xd5 + 30, drawn.y + 0x3c + drawn.height));
    EXPECT_EQ(scene.world.Dialogs().current, Ui::MessageBoxDialog);
    static_cast<void>(Click(scene, windows.ports, written.x + 0xd5 + 3, written.y + 0x3c + 3));
    EXPECT_EQ(scene.world.Dialogs().current, Ui::ChaosCastleDialog);
}

// A resize moves 0x9c's row (its height goes by the font's step): the same rule.
TEST_F(DialogZonesTest, AResizedConfirmBoxIsClickedWhereItNowIsBeforeTheNextDraw)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const auto state =
        std::ranges::find(Tests::DialogStates(), "confirm-two-buttons-2-rows", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Draw(windows, scene);

    const auto rows = static_cast<int>(scene.world.States().social.confirmBox.lines.size());
    const auto heightOn = [rows](Core::PixelSize screen)
    { return (Render::Text::FontStepFor(Render::ScreenLayout::For(screen)) + 2) * rows; };
    const int drawn = heightOn(Xga);
    const int resized = heightOn(FullHd);
    ASSERT_NE(drawn, resized);
    // The last row of the lower button's box that the other does not reach, and the first of the higher one's.
    const int onlyNew = resized > drawn ? resized + 156 : resized + 140;
    const int onlyOld = resized > drawn ? drawn + 140 : drawn + 156;

    // This box's answer leaves it open (its id is not the shop's): what tells is whether its button took the click.
    EXPECT_FALSE(Click(scene, windows.ports, 0xff + 3, onlyOld, FullHd));
    EXPECT_TRUE(Click(scene, windows.ports, 0xff + 3, onlyNew, FullHd));
}

TEST_F(DialogZonesTest, TheItemAndTheButtonsShareTheOpeningRule)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    DialogScene scene(m_data);
    OpenTheItemQuestion(scene, m_data);
    const Ui::DialogButton yes = scene.world.DialogBox().buttons[0];
    const Ui::Rect original{.x = yes.x + 0xd5, .y = yes.y + 0x64, .width = yes.width, .height = yes.height};
    const auto zone = [&] { return Ui::DialogZoneOr(&windows.ports, scene.world.Dialogs(), "boton", 0, original).y; };
    Draw(windows, scene);
    ExpectTheBox(windows.windows->ItemBox(scene.world.Dialogs()), MovedItemBox);
    EXPECT_EQ(zone(), original.y + 10);

    Ui::PushDialog(scene.world.Dialogs(), 0);
    Ui::PushDialog(scene.world.Dialogs(), ItemQuestionId);
    ExpectTheBox(windows.windows->ItemBox(scene.world.Dialogs()), OriginalItemBox);
    EXPECT_EQ(zone(), original.y);
    Draw(windows, scene);
    ExpectTheBox(windows.windows->ItemBox(scene.world.Dialogs()), MovedItemBox);
    EXPECT_EQ(zone(), original.y + 10);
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

// The skin swaps 0x9c's two buttons: each lights where it stands.
TEST_F(DialogZonesTest, ASwappedConfirmBoxLightsTheButtonUnderTheMouse)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    const auto state =
        std::ranges::find(Tests::DialogStates(), "confirm-two-buttons-2-rows", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    const auto rows = static_cast<int>(scene.world.States().social.confirmBox.lines.size());
    const int y = (Render::Text::FontStepFor(Render::ScreenLayout::For(Xga)) + 2) * rows + 148;
    scene.mouse = {.x = 350, .y = y};
    Draw(windows, scene);
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"encima", "normal"})) << "the yes, where the no was";
    scene.mouse = {.x = 270, .y = y};
    Draw(windows, scene);
    EXPECT_EQ(states, (std::vector<std::string>{"normal", "encima"})) << "the no, where the yes was";
}

// The skin's answers lie 20 units to the right: the second lights and is taken there, not where only the original lay.
TEST_F(DialogZonesTest, AMovedAnswerMovesItsLightAndItsClick)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> kinds;
    const auto shown = windows.ports.show;
    windows.ports.show = [&kinds, shown](const Ui::DialogView& view)
    {
        kinds.clear();
        for (const Ui::DialogRowView& row : view.rows)
            kinds.push_back(row.kind);
        shown(view);
    };
    const auto state = std::ranges::find(Tests::DialogStates(), "answers-3-second-hovered", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    // The step reads the answer in Dialog.bmd, which the state's opener made of its own: three that lead nowhere.
    Tables::DialogTable& table = scene.world.States().tables.dialogs;
    table.resize(Tables::DialogCount);
    table.front().answerCount = 3;
    table.front().next.fill(-1);
    const int y = scene.mouse.y;
    const auto lit = [&kinds] { return std::ranges::count(kinds, "respuesta-encima"); };

    scene.mouse = {.x = 440, .y = y};
    Draw(windows, scene);
    Draw(windows, scene);
    EXPECT_EQ(lit(), 1) << "where only the moved answer lies";
    scene.mouse = {.x = 220, .y = y};
    Draw(windows, scene);
    EXPECT_EQ(lit(), 0) << "where only the original answer lay";
    EXPECT_FALSE(Click(scene, windows.ports, 220, y));
    EXPECT_TRUE(Click(scene, windows.ports, 440, y));
}

std::vector<glm::vec2> PositionsOf(const Render::GuiDrawList& list)
{
    std::vector<glm::vec2> positions;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        for (const Render::GuiVertex& vertex : list.Vertices(command.mesh))
            positions.push_back(vertex.position + command.translation);
    }
    return positions;
}

// The skin moves each answer's `.dentro` 20 units right and 5 lower by a rule: its letters go with its zone, and
// nothing else of the dialog moves.
TEST_F(DialogZonesTest, AMovedAnswerTakesItsLettersAlong)
{
    const Tests::GuiSkins skins;
    const auto state = std::ranges::find(Tests::DialogStates(), "answers-3-second-hovered", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    // One host at a time: RmlUi is one in the process.
    const auto positionsOf = [&](const Tests::GuiSkins* files, const std::string& skin)
    {
        DialogDocuments windows(Xga, files, skin);
        EXPECT_TRUE(windows.Opened());
        if (!windows.Opened())
            return std::vector<glm::vec2>{};
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        scene.mouse = {};
        Draw(windows, scene);
        return PositionsOf(windows.documents.list);
    };
    const std::vector<glm::vec2> original = positionsOf(nullptr, std::string(Gui::Season1Skin));
    const std::vector<glm::vec2> moved = positionsOf(&skins, "movida");
    ASSERT_EQ(original.size(), moved.size());
    constexpr float PixelsPerUnit = 1.6f;
    std::size_t count = 0;
    for (std::size_t index = 0; index < original.size(); ++index)
    {
        const glm::vec2 by = moved[index] - original[index];
        if (by == glm::vec2(0.0f))
            continue;
        ++count;
        EXPECT_NEAR(by.x, 20.0f * PixelsPerUnit, 0.01f);
        EXPECT_NEAR(std::abs(by.y), 5.0f * PixelsPerUnit, 0.01f);
    }
    // Three answers, each with more than one letter's quad.
    EXPECT_GT(count, 12U);
}

// 0xa8's third button, 10 units lower in the skin: it is pressed where it stands.
TEST_F(DialogZonesTest, AMovedThirdButtonMovesItsClick)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    const auto state = std::ranges::find(Tests::DialogStates(), "question-a8", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Draw(windows, scene);
    const Ui::DialogButton third = scene.world.DialogBox().thirdButton;
    const int x = third.x + 0xd5 + 3;
    const int top = third.y + 0x64;

    static_cast<void>(Click(scene, windows.ports, x, top + 2));
    EXPECT_EQ(scene.world.Dialogs().current, 0xa8) << "where only the original button lay";
    static_cast<void>(Click(scene, windows.ports, x, top + third.height + 5));
    EXPECT_NE(scene.world.Dialogs().current, 0xa8);
}

// The shop box's two, 20 units to the right in the skin.
TEST_F(DialogZonesTest, AMovedShopButtonMovesItsLightAndItsClick)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    const auto state = std::ranges::find(Tests::DialogStates(), "shop-title-typed", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    for (const auto& [original, moved, lit] : {std::tuple{260, 320, std::vector<std::string>{"encima", "normal"}},
                                               std::tuple{335, 395, std::vector<std::string>{"normal", "encima"}}})
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        scene.mouse = {.x = moved, .y = 0xa8};
        Draw(windows, scene);
        Draw(windows, scene);
        EXPECT_EQ(states, lit) << "where only the moved button lies";
        scene.mouse = {.x = original, .y = 0xa8};
        Draw(windows, scene);
        EXPECT_EQ(states, (std::vector<std::string>{"normal", "normal"})) << "where only the original one lay";
        EXPECT_FALSE(Click(scene, windows.ports, original, 0xa8));
        EXPECT_TRUE(Click(scene, windows.ports, moved, 0xa8));
    }
}

// The skin `movida` swaps 0x9c's two buttons: the yes opens the waiting dialog, whose zones are the original's boxes
// again, and the press must not answer the no that now lies under it.
TEST_F(MovedDialogSceneTest, OnePressOnASwappedConfirmBoxAnswersOnce)
{
    ASSERT_TRUE(PersonalShop::OpenTheConfirmBox(m_world->States().social.confirmBox, m_world->Dialogs(),
                                                PersonalShop::OpenShopConfirm, "abrir", 2));
    Ui::PushDialog(m_world->Dialogs(), PartyInviteId);
    Run("the box drawn");
    const int height = Render::Text::FontStepFor(Render::ScreenLayout::For(Screen())) + 2;

    Press(350.0f, static_cast<float>(height + 148));

    EXPECT_EQ(m_world->Dialogs().current, PartyInviteId);
}

// The zones of the chaos box mode and the jewel mix, with the numbers of the original's mouse tests (edges included).
std::vector<Zone> ZonesOfTheMix(DialogScene& scene)
{
    const std::int32_t id = scene.world.Dialogs().current;
    std::vector<Zone> zones;
    const auto add = [&zones](std::string_view name, int index, int x, int y, int width, int height)
    { zones.push_back({.name = name, .index = index, .box = {.x = x, .y = y, .width = width, .height = height}}); };
    if (id == 0x8e)
    {
        for (int mode = 0; mode < 2; ++mode)
        {
            add("modo", mode, 245, 190 + 85 * mode, 150, 35);
            add("modo-clic", mode, 245, 180 + 85 * mode, 150, 35);
        }
    }
    if (id == 0xa1)
    {
        add("opcion", 0, 245, 190, 150, 35);
        add("opcion", 1, 245, 255, 150, 35);
        add("cancelar", -1, 279, 320, 81, 25);
    }
    if (id == 0xa2)
    {
        for (int kind = 0; kind < 2; ++kind)
        {
            add("joya", kind, 235 + 90 * kind, 185, 80, 25);
            add("joya-clic", kind, 245 + 80 * kind, 185, 80, 25);
        }
        for (int bundle = 0; bundle < 3; ++bundle)
        {
            add("paquete", bundle, 235, 225 + 45 * bundle, 170, 35);
            add("paquete-clic", bundle, 245, 225 + 45 * bundle, 150, 35);
        }
        add("cancelar", -1, 279, 365, 81, 25);
    }
    if (id == 0xa4)
    {
        add("joya-separar", 0, 235, 160, 80, 25);
        add("joya-separar", 1, 315, 160, 80, 25);
        // 279.5 to 359.5, 234.5 to 314.5 and 324.5 to 404.5 over a mouse in whole units.
        if (scene.world.States().chaosMix.jewels.kind == 0xff)
        {
            add("cerrar", -1, 280, 200, 79, 25);
        }
        else
        {
            add("aceptar", -1, 235, 359, 79, 25);
            add("cancelar", -1, 325, 359, 79, 25);
            add("lista", -1, 228, 240, 180, 109);
        }
    }
    if (id == 0xa6)
        add("aceptar", -1, 287, 170, 65, 25);
    return zones;
}

// The zones of every recorded state of the mix.
constexpr std::size_t MixZones = 190;

TEST_F(DialogZonesTest, TheMixZonesAreTheOriginalsAtEveryPixel)
{
    const auto expectOn = [this](DialogDocuments& windows)
    {
        std::size_t checked = 0;
        for (const Tests::DialogState* state : Tests::MixDocumentStates(m_data))
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state->name, windows.screen.width, windows.screen.height));
            DialogScene scene(m_data);
            scene.sprites.Begin(windows.screen);
            scene.Open(*state);
            Draw(windows, scene);
            for (const Zone& zone : ZonesOfTheMix(scene))
            {
                const Ui::Rect found =
                    Ui::DialogZoneOr(&windows.ports, scene.world.Dialogs(), zone.name, zone.index, {});
                EXPECT_EQ(found.x, zone.box.x) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.y, zone.box.y) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.width, zone.box.width) << zone.name << ' ' << zone.index;
                EXPECT_EQ(found.height, zone.box.height) << zone.name << ' ' << zone.index;
                ++checked;
            }
        }
        return checked;
    };
    for (const int percent : {100, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : {Xga, FullHd})
        {
            DialogDocuments windows(screen);
            ASSERT_TRUE(windows.Opened());
            EXPECT_EQ(expectOn(windows), MixZones);
        }
        DialogDocuments resized(Xga);
        ASSERT_TRUE(resized.Opened());
        resized.documents.host->Resize(Hd900);
        resized.screen = Hd900;
        EXPECT_EQ(expectOn(resized), MixZones);
    }
}

// Q-C951: season1 lights each jewel where it is drawn and takes its press from 245 + 80 * kind.
TEST_F(DialogZonesTest, TheJewelsKeepTheirTwoEdges)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-choice-none", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    // At 240 only the first jewel's art; at 320 only its click box; at 405 the second's two.
    for (const auto& [x, kind] : {std::pair{240, 0xff}, std::pair{320, 0}, std::pair{405, 1}})
    {
        SCOPED_TRACE(x);
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        Draw(windows, scene);
        static_cast<void>(Click(scene, windows.ports, x, 195));
        EXPECT_EQ(scene.world.States().chaosMix.jewels.kind, kind);
    }
}

// The skin's second jewel: before the first draw the original's box takes the press; after it, the moved one lights.
TEST_F(DialogZonesTest, AMovedJewelLightsAfterTheFirstDraw)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-choice-none", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene first(m_data);
    first.sprites.Begin(Xga);
    first.Open(*state);
    static_cast<void>(Click(first, windows.ports, 335, 195));
    EXPECT_EQ(first.world.States().chaosMix.jewels.kind, 1) << "the original box before the first draw";

    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    scene.mouse = {.x = 420, .y = 195};
    Draw(windows, scene);
    Draw(windows, scene);
    ASSERT_GE(states.size(), 2u);
    EXPECT_EQ(states[1], "encima") << "where only the moved jewel lies";
    scene.mouse = {.x = 335, .y = 195};
    Draw(windows, scene);
    EXPECT_EQ(states[1], "no-elegido") << "where only the original one lay";
}

// A document that puts 0xa1's first button over the original's cancel and the cancel elsewhere: the button opens a
// dialog, whose boxes start over, and the same press must not test the original's cancel under it.
TEST_F(DialogZonesTest, OnePressOnAMovedMenuButtonDoesNotCloseTheMix)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-menu", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    Ui::DialogZones zones;
    zones.Set(
        [](std::string_view zone, int index) -> std::optional<Ui::Rect>
        {
            if (zone == "opcion" && index == 0)
                return Ui::Rect{.x = 279, .y = 320, .width = 81, .height = 25};
            if (zone == "cancelar")
                return Ui::Rect{.x = 0, .y = 0, .width = 1, .height = 1};
            return std::nullopt;
        });
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    zones.Seen(scene.world.Dialogs().openings);
    zones.Drawn();
    Ui::DialogPorts ports;
    ports.zones = &zones;

    static_cast<void>(Click(scene, ports, 290, 330));

    EXPECT_EQ(scene.world.Dialogs().current, 0xa2);
}

// R34: a press belongs to one place, the first that the step tests.
std::optional<Ui::Rect> PlaceAt(std::string_view zone, std::string_view wanted, Ui::Rect box)
{
    if (zone == wanted)
        return box;
    return std::nullopt;
}

// The dialog of `name`, open, with zones set by hand (nullopt: the original's box).
struct HandZones
{
    Ui::DialogZones zones;
    Ui::DialogPorts ports;

    void Set(const DialogScene& scene, Ui::WindowZones found)
    {
        zones.Set(std::move(found));
        zones.Seen(scene.world.Dialogs().openings);
        zones.Drawn();
        ports.zones = &zones;
    }
};

TEST_F(DialogZonesTest, ACancelOverAMixOptionDoesNotCloseWhatTheOptionOpened)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-menu", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    HandZones hand;
    hand.Set(scene, [](std::string_view zone, int) { return PlaceAt(zone, "cancelar", {245, 190, 150, 35}); });

    static_cast<void>(Click(scene, hand.ports, 290, 200));

    EXPECT_EQ(scene.world.Dialogs().current, 0xa2);
}

TEST_F(DialogZonesTest, AJewelOverABundleIsOnlyChosen)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-choice-none", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    HandZones hand;
    hand.Set(scene,
             [](std::string_view zone, int index) -> std::optional<Ui::Rect>
             {
                 if (index == 0 && (zone == "joya-clic" || zone == "paquete-clic"))
                     return Ui::Rect{245, 185, 80, 25};
                 return std::nullopt;
             });

    static_cast<void>(Click(scene, hand.ports, 250, 195));

    const ChaosMix::JewelMixState& jewels = scene.world.States().chaosMix.jewels;
    EXPECT_EQ(jewels.kind, 0);
    EXPECT_EQ(jewels.count, 0xff) << "the bundle under the jewel is not asked for";
}

TEST_F(DialogZonesTest, ACancelOverABundleDoesNotCloseItsQuestion)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-choice-none", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    scene.world.States().chaosMix.jewels.kind = 0;
    for (std::size_t cell = 0; cell < 10; ++cell)
        scene.world.Inventory().cells[cell].id =
            static_cast<std::uint16_t>(Tables::Number(Tables::ItemCodes::JewelOfBless));
    HandZones hand;
    hand.Set(scene, [](std::string_view zone, int) { return PlaceAt(zone, "cancelar", {245, 225, 150, 35}); });

    static_cast<void>(Click(scene, hand.ports, 250, 240));

    EXPECT_EQ(scene.world.Dialogs().current, 0xa3);
    EXPECT_EQ(scene.world.States().chaosMix.jewels.kind, 0);
}

// 0xa4's list over the OK or the cancel: its up arrow does not spend the click.
TEST_F(DialogZonesTest, ABundleListArrowOverTheCancelOrTheOkOnlyScrolls)
{
    const auto state =
        std::ranges::find(Tests::DialogStates(), "jewel-unmix-soul-12-bundles-scrolled", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    for (const std::string_view under : {std::string_view{"cancelar"}, std::string_view{"aceptar"}})
    {
        SCOPED_TRACE(under);
        DialogDocuments windows(Xga);
        ASSERT_TRUE(windows.Opened());
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        Draw(windows, scene);
        ChaosMix::JewelBundleList& list = scene.world.States().chaosMix.jewels.bundles;
        const int first = list.scroll;
        list.selection = 1;
        list.arrowRepeat = 0;
        HandZones hand;
        hand.Set(scene, [under](std::string_view zone, int) { return PlaceAt(zone, under, {395, 238, 20, 20}); });

        static_cast<void>(Click(scene, hand.ports, 400, 244));

        EXPECT_EQ(list.scroll, first + 1);
        EXPECT_EQ(scene.world.Dialogs().current, 0xa4);
    }
}

// The unmix's cancel alone stands elsewhere than the one beside the OK: after a jewel is chosen and before the next
// draw, the document's layout without it must not move the other.
TEST_F(DialogZonesTest, AJewelChosenWithoutADrawKeepsTheUnmixCancelsPlace)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const auto state = std::ranges::find(Tests::DialogStates(), "jewel-unmix-none", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Draw(windows, scene);
    scene.world.States().chaosMix.jewels.kind = 1;

    EXPECT_FALSE(Click(scene, windows.ports, 290, 210)) << "where the cancel alone was";
    EXPECT_EQ(scene.world.Dialogs().current, 0xa4);
    static_cast<void>(Click(scene, windows.ports, 330, 370));
    EXPECT_EQ(scene.world.Dialogs().current, 0) << "the original cancel beside the OK";
}

// The six dialogs share a document, whose parent says which is open: the skin's rule for 0xa1's cancel (30 units to the
// right) leaves 0xa2's where it was.
TEST_F(DialogZonesTest, ARuleForOneMixDialogLeavesTheOthersCancelInItsPlace)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    for (const auto& [name, x, y] : {std::tuple{"jewel-menu", 309, 320}, std::tuple{"jewel-choice-none", 279, 365}})
    {
        SCOPED_TRACE(name);
        const auto state = std::ranges::find(Tests::DialogStates(), name, &Tests::DialogState::name);
        ASSERT_NE(state, Tests::DialogStates().end());
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        Draw(windows, scene);
        const Ui::Rect cancel = Ui::DialogZoneOr(&windows.ports, scene.world.Dialogs(), "cancelar", -1, {});
        EXPECT_EQ(cancel.x, x);
        EXPECT_EQ(cancel.y, y);
    }
}

// A clickable place of the mix: the state that shows it, the zones that take its press and light it (none for 0xa4's
// OK, which never lights) and the original's box, by its middle.
struct MixPlace
{
    std::string_view state;
    std::string_view press;
    std::string_view light;
    int index = -1;
    Ui::Point original{};
};

constexpr std::array<MixPlace, 16> MixPlaces{{
    {"chaos-mode", "modo-clic", "modo", 0, {320, 197}},
    {"chaos-mode", "modo-clic", "modo", 1, {320, 282}},
    {"jewel-menu", "opcion", "opcion", 0, {320, 207}},
    {"jewel-menu", "opcion", "opcion", 1, {320, 272}},
    {"jewel-menu", "cancelar", "cancelar", -1, {320, 332}},
    {"jewel-choice-none", "joya-clic", "joya", 0, {285, 197}},
    {"jewel-choice-none", "joya-clic", "joya", 1, {365, 197}},
    {"jewel-choice-bless", "paquete-clic", "paquete", 0, {320, 242}},
    {"jewel-choice-bless", "paquete-clic", "paquete", 1, {320, 287}},
    {"jewel-choice-bless", "paquete-clic", "paquete", 2, {320, 332}},
    {"jewel-choice-bless", "cancelar", "cancelar", -1, {320, 377}},
    {"jewel-unmix-none", "joya-separar", "joya-separar", 0, {275, 172}},
    {"jewel-unmix-none", "cerrar", "cerrar", -1, {320, 212}},
    {"jewel-unmix-soul-3-bundles-chosen", "aceptar", "", -1, {275, 371}},
    {"jewel-unmix-soul-3-bundles-chosen", "cancelar", "cancelar", -1, {365, 371}},
    {"jewel-result-mode-0", "aceptar", "aceptar", -1, {320, 182}},
}};

// Where the test moves a place: over nothing of the mix.
constexpr Ui::Rect MovedPlace{20, 420, 40, 20};

Ui::WindowZones Moved(std::string_view wanted, int wantedIndex)
{
    return [wanted, wantedIndex](std::string_view zone, int index) -> std::optional<Ui::Rect>
    {
        if (zone == wanted && index == wantedIndex)
            return MovedPlace;
        return std::nullopt;
    };
}

// What a press of the mix writes.
auto WrittenByTheMix(DialogScene& scene)
{
    const ChaosMix::ChaosMixState& mix = scene.world.States().chaosMix;
    return std::tuple{scene.world.Dialogs().current,
                      mix.chaosMixMode,
                      mix.jewels.mode,
                      mix.jewels.kind,
                      mix.jewels.count,
                      mix.jewels.cell,
                      mix.jewels.price,
                      scene.world.Mouse().updateTimeMax};
}

TEST_F(DialogZonesTest, EveryPlaceOfTheMixIsPressedWhereItsZoneIs)
{
    for (const MixPlace& place : MixPlaces)
    {
        SCOPED_TRACE(std::format("{} {} {}", place.state, place.press, place.index));
        const auto state = std::ranges::find(Tests::DialogStates(), place.state, &Tests::DialogState::name);
        ASSERT_NE(state, Tests::DialogStates().end());
        for (const bool moved : {false, true})
        {
            DialogScene scene(m_data);
            scene.sprites.Begin(Xga);
            scene.Open(*state);
            HandZones hand;
            hand.Set(scene, Moved(place.press, place.index));
            const auto before = WrittenByTheMix(scene);
            if (moved)
                static_cast<void>(Click(scene, hand.ports, 30, 430));
            else
                static_cast<void>(Click(scene, hand.ports, place.original.x, place.original.y));
            EXPECT_EQ(WrittenByTheMix(scene) != before, moved) << (moved ? "at the zone" : "at the original's box");
        }
    }
}

TEST_F(DialogZonesTest, EveryPlaceOfTheMixIsLitWhereItsZoneIs)
{
    DialogDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    std::vector<std::string> states;
    ListenForTheStates(windows, states);
    for (const MixPlace& place : MixPlaces)
    {
        if (place.light.empty())
            continue;
        SCOPED_TRACE(std::format("{} {} {}", place.state, place.light, place.index));
        const auto state = std::ranges::find(Tests::DialogStates(), place.state, &Tests::DialogState::name);
        ASSERT_NE(state, Tests::DialogStates().end());
        DialogScene scene(m_data);
        scene.sprites.Begin(Xga);
        scene.Open(*state);
        HandZones hand;
        hand.Set(scene, Moved(place.light, place.index));
        windows.ports.zones = &hand.zones;
        const auto litAt = [&](int x, int y)
        {
            scene.mouse = {.x = x, .y = y};
            Draw(windows, scene);
            return states;
        };
        const std::vector<std::string> unlit = litAt(0, 0);
        EXPECT_NE(litAt(30, 430), unlit) << "at the zone";
        EXPECT_EQ(litAt(place.original.x, place.original.y), unlit) << "at the original's box";
    }
}

// The skin's list lies 10 units lower: its rows and its bar's arrows are pressed there.
TEST_F(DialogZonesTest, TheBundleListFollowsItsZone)
{
    const Tests::GuiSkins skins;
    DialogDocuments windows(Xga, &skins, "movida");
    ASSERT_TRUE(windows.Opened());
    const auto state =
        std::ranges::find(Tests::DialogStates(), "jewel-unmix-soul-12-bundles-scrolled", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Draw(windows, scene);
    Draw(windows, scene);
    ChaosMix::JewelBundleList& list = scene.world.States().chaosMix.jewels.bundles;
    // Rows of 13 from the bottom up; the eighth, at the top, spans 240 to 253 in the original and 250 to 263 in the
    // skin.
    const int first = list.scroll;
    ASSERT_LT(first, 4);
    list.selection = 0;
    static_cast<void>(Click(scene, windows.ports, 240, 246));
    EXPECT_EQ(list.selection, 0) << "where only the original top row lay";
    static_cast<void>(Click(scene, windows.ports, 240, 256));
    EXPECT_EQ(list.selection, first + 8) << "where the moved top row lies";

    // The fill lights the arrow where it stands too.
    bool pressed = false;
    const auto shown = windows.ports.show;
    windows.ports.show = [&pressed, shown](const Ui::DialogView& view)
    {
        pressed = view.list.upPressed;
        shown(view);
    };
    scene.world.Mouse().pendingClick = true;
    scene.mouse = {.x = 400, .y = 244};
    Draw(windows, scene);
    EXPECT_FALSE(pressed) << "where only the original arrow lay";
    scene.mouse = {.x = 400, .y = 258};
    Draw(windows, scene);
    EXPECT_TRUE(pressed) << "where only the moved arrow lies";
    scene.world.Mouse().pendingClick = false;

    // The bar's up arrow, 13 x 13 from 13 left of the right edge (mode 1): y 240 in the original, 250 in the skin.
    list.arrowRepeat = 0;
    static_cast<void>(Click(scene, windows.ports, 400, 244));
    EXPECT_EQ(list.scroll, first) << "where only the original arrow lay";
    list.arrowRepeat = 0;
    static_cast<void>(Click(scene, windows.ports, 400, 258));
    EXPECT_EQ(list.scroll, first + 1) << "where only the moved arrow lies";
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

// The panels' dialog's and /move's clicks come from their documents too: `movida` puts the panels' first button 20
// units to the right and /move's rows 10 lower.

// The buttons' boxes as the flags place them (0x660bc8: 0x127 alone, 0x104 and 0x14a in two), 0x32 x 0x12.
std::vector<Zone> ZonesOfThePanelsDialog(const Ui::PanelDialogState& dialog)
{
    const auto button = [&dialog](int slot, std::size_t index, int left)
    {
        return Zone{.name = "boton",
                    .index = slot,
                    .box = {.x = left, .y = dialog.buttons[index].base.y, .width = 0x32, .height = 0x12}};
    };
    if ((dialog.flags & Ui::PanelDialogOk) != 0)
        return {button(0, Ui::PanelOkButton, 0x127)};
    if ((dialog.flags & Ui::PanelDialogYesNo) != 0)
        return {button(0, Ui::PanelOkButton, 0x104), button(1, Ui::PanelNoButton, 0x14a)};
    return {button(0, Ui::PanelConfirmButton, 0x104), button(1, Ui::PanelCancelButton, 0x14a)};
}

// /move's rows, one for each destination from a row and 0x1a down, and its close row, 6 and a row above the bottom; all
// from 3 to 2 short of the width of the screen's design (0x448fbd), a row of the font's step and 2 high.
std::vector<Zone> ZonesOfTheMoveWindow(std::size_t destinations, Core::PixelSize screen)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    const Core::PixelSize switched = layout.SwitchScreen(Render::Canvas::Left);
    const int design = Render::DesignWidthFor(switched.width);
    const int designed = design == 640 ? 0xbe : design == 800 ? 0xaa : design == 1024 ? 0x96 : 0x82;
    const int width = Render::AtPixelSizeOf(designed, design, switched);
    const auto step = static_cast<std::uint32_t>(Render::Text::FontStepFor(layout));
    const int row = static_cast<int>(Render::ReferenceFromPixelsX(step, layout.CanvasArea(Render::Canvas::Left))) + 2;
    const int count = static_cast<int>(destinations);
    std::vector<Zone> zones;
    for (int index = 0; index < count; ++index)
        zones.push_back({.name = "fila",
                         .index = index,
                         .box = {.x = 3, .y = row * (index + 1) + 0x1a, .width = width - 5, .height = row}});
    zones.push_back(
        {.name = "cerrar", .box = {.x = 3, .y = count * row + 0x3c - row - 6, .width = width - 5, .height = row}});
    return zones;
}

// Each of `states` shown on `windows`' screen: its zones are the original's boxes. The number of zones checked.
std::size_t ExpectThePanelAndMoveZonesOn(DialogDocuments& windows, const Tables::GameData& data,
                                         const std::vector<const Tests::DialogState*>& states)
{
    std::size_t checked = 0;
    for (const Tests::DialogState* state : states)
    {
        SCOPED_TRACE(std::format("{} on {} x {}", state->name, windows.screen.width, windows.screen.height));
        DialogScene scene(data);
        scene.sprites.Begin(windows.screen);
        scene.Open(*state);
        windows.documents.list.ClearCommands();
        const auto drawn = windows.DrawThePiece(scene, state->piece);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        const bool move = state->piece == Tests::DialogPiece::Move;
        const Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
        const Ui::DialogZones& zones = move ? windows.windows->MoveZones() : windows.windows->PanelZones();
        const std::uint32_t openings = move ? scene.world.Panels().moveOpenings : dialog.openings;
        for (const Zone& zone : move ? ZonesOfTheMoveWindow(scene.world.States().tables.moves.size(), windows.screen)
                                     : ZonesOfThePanelsDialog(dialog))
        {
            const Ui::Rect found = Ui::ZoneOfTheOpeningOr(&zones, openings, zone.name, zone.index, {});
            EXPECT_EQ(found.x, zone.box.x) << zone.name << ' ' << zone.index;
            EXPECT_EQ(found.y, zone.box.y) << zone.name << ' ' << zone.index;
            EXPECT_EQ(found.width, zone.box.width) << zone.name << ' ' << zone.index;
            EXPECT_EQ(found.height, zone.box.height) << zone.name << ' ' << zone.index;
            ++checked;
        }
    }
    return checked;
}

TEST_F(DialogZonesTest, ThePanelsAndMoveZonesAreTheOriginalsAtEveryPixel)
{
    std::vector<Core::PixelSize> screens;
    std::vector<const Tests::DialogState*> states;
    for (const Tests::DialogState& state : Tests::DialogStates())
    {
        if (state.piece != Tests::DialogPiece::PanelDialog && state.piece != Tests::DialogPiece::Move)
            continue;
        states.push_back(&state);
        for (const Core::PixelSize screen : Tests::DialogScreensOf(state))
        {
            if (std::ranges::find(screens, screen) == screens.end())
                screens.push_back(screen);
        }
    }
    ASSERT_GE(screens.size(), 4u);
    for (const int percent : {100, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        for (const Core::PixelSize screen : screens)
        {
            DialogDocuments windows(screen);
            ASSERT_TRUE(windows.Opened());
            EXPECT_GT(ExpectThePanelAndMoveZonesOn(windows, m_data, Tests::PanelAndMoveStates(screen)), 0u);
        }
        DialogDocuments resized(Xga);
        ASSERT_TRUE(resized.Opened());
        resized.documents.host->Resize(Hd900);
        resized.screen = Hd900;
        // The states of every screen, on the resized one.
        EXPECT_GT(ExpectThePanelAndMoveZonesOn(resized, m_data, states), 0u);
    }
}

// A press at (x, y) on the panels' dialog's step and its release at `releaseX` (x without it), with the game's zones:
// the reason it answers with.
std::optional<std::uint32_t> PressThePanels(Kernel::WorldState& world, int x, int y,
                                            std::optional<int> releaseX = std::nullopt)
{
    std::optional<std::uint32_t> reason;
    const Ui::PanelDialogAnswer answer = [&reason](Ui::PanelDialogOwner, std::uint32_t given)
    {
        reason = given;
        return Core::Expected<bool, std::string>(false);
    };
    Ui::PanelDialogState& dialog = world.Panels().delegated.panelDialog;
    const Ui::DialogZones* zones = world.States().guild.dialogPorts.zones;
    for (const bool release : {false, true})
    {
        world.Mouse().pendingClick = !release;
        world.Mouse().releasedClick = release;
        const int at = release ? releaseX.value_or(x) : x;
        const auto stepped = Ui::StepThePanelDialog(dialog, Ui::OldWindowGlobalsOf(world), at, y, 0, answer, zones);
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
    }
    world.Mouse().releasedClick = false;
    return reason;
}

// The 50 with the key 0x0456 (the hero's here, the one player the scene can draw) asking to join the guild: the
// panels' dialog with Confirm and Cancel. The packet is taken at once, without a frame.
void SendTheJoinRequest(Tests::DialogPressScene& scene)
{
    scene.World().Hero().key = 0x0456;
    scene.Packet(Tests::BytesOf({0xc1, 0x05, 0x50, 0x04, 0x56}));
}

TEST(DialogZonesSceneTest, AJustOpenedPanelsDialogClicksTheOriginalBox)
{
    Tests::DialogPressScene scene(Xga, "movida");
    scene.Begin();
    ASSERT_FALSE(testing::Test::HasFatalFailure());
    scene.ResetTheWorld();
    SendTheJoinRequest(scene);
    static_cast<void>(scene.Frame("drawn"));
    Ui::PanelDialogState& dialog = scene.World().Panels().delegated.panelDialog;
    const int y = dialog.buttons[Ui::PanelConfirmButton].base.y + 9;
    // The drawn dialog's Confirm is the moved one, 280 to 330.
    EXPECT_EQ(PressThePanels(scene.World(), 265, y), std::nullopt);
    EXPECT_EQ(PressThePanels(scene.World(), 315, y), Ui::PanelAnswerConfirm);
    dialog.opened = 0;
    SendTheJoinRequest(scene);
    // Before the first draw: the original, 260 to 310.
    EXPECT_EQ(PressThePanels(scene.World(), 315, y), std::nullopt);
    EXPECT_EQ(PressThePanels(scene.World(), 265, y), Ui::PanelAnswerConfirm);
    scene.End();
}

// M twice between two frames closes and opens the window: its rows are the original's until the next draw.
TEST(DialogZonesSceneTest, AReopenedMoveWindowStartsFromTheOriginalRows)
{
    Tests::DialogPressScene scene(Xga, "movida");
    scene.Begin();
    ASSERT_FALSE(testing::Test::HasFatalFailure());
    scene.ResetTheWorld();
    scene.OpenTheState("move");
    static_cast<void>(scene.Frame("drawn"));
    Kernel::WorldState& world = scene.World();
    Crt::CrtRandom random;
    const Input::InputState input;
    const Ui::DialogZones* zones = world.States().movePorts.zones;
    ASSERT_NE(zones, nullptr);
    const auto rowOf = [&] { return Ui::ZoneOfTheOpeningOr(zones, world.Panels().moveOpenings, "fila", 0, {}); };
    const Ui::Rect moved = rowOf();
    ASSERT_GT(moved.height, 0);
    // Where only the original row lies, above the moved one; without the chat, a press that the row takes is an error.
    const auto press = [&]
    {
        Ui::GameUiContext context{.world = world, .random = random, .input = input};
        context.texts = &*scene.Data().text;
        context.mouseX = 20;
        context.mouseY = moved.y - 5;
        context.screen = Xga;
        world.Mouse().leftHeld = true;
        const auto stepped = Hud::StepTheMoveWindow(context, world.States().tables, &world.States().movePorts);
        world.Mouse().leftHeld = false;
        return !stepped.HasValue();
    };
    EXPECT_FALSE(press());
    Ui::PanelRegistry panels(world, random);
    ASSERT_TRUE(panels.Close(Ui::MovePanel).HasValue());
    ASSERT_TRUE(panels.Open(Ui::MovePanel).HasValue());
    EXPECT_TRUE(press());
    scene.End();
}

// A skin that puts the panels' two buttons on one place: the press is the first's alone.
TEST_F(DialogZonesTest, APressUnderBothPanelsButtonsIsTheFirsts)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "panels-yes-no", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Ui::DialogZones zones;
    zones.Set([](std::string_view, int) -> std::optional<Ui::Rect> { return Ui::Rect{20, 400, 50, 18}; });
    zones.Seen(scene.world.Panels().delegated.panelDialog.openings);
    zones.Drawn();
    scene.world.States().guild.dialogPorts.zones = &zones;

    EXPECT_EQ(PressThePanels(scene.world, 30, 405), Ui::PanelAnswerOk);
    EXPECT_EQ(scene.world.Panels().delegated.panelDialog.buttons[Ui::PanelNoButton].pressed, 0);
}

// A skin that puts the No partly under the Yes: a press where only the No lies is still the No's when it is released
// on the part they share.
TEST_F(DialogZonesTest, APanelsPressReleasedUnderTheFirstButtonIsStillTheSeconds)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "panels-yes-no", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    DialogScene scene(m_data);
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    Ui::DialogZones zones;
    zones.Set([](std::string_view, int index) -> std::optional<Ui::Rect>
              { return Ui::Rect{index == 0 ? 20 : 60, 400, 50, 18}; });
    zones.Seen(scene.world.Panels().delegated.panelDialog.openings);
    zones.Drawn();
    scene.world.States().guild.dialogPorts.zones = &zones;

    EXPECT_EQ(PressThePanels(scene.world, 90, 405, 65), Ui::PanelAnswerNo);
}

// What a step of the /move window does with the mouse at (x, y). Without the chat, a row that takes the press is an
// error.
struct MoveStep
{
    bool rowTaken = false;
    bool closed = false;
    int mouseOnUi = 0;
};

MoveStep StepTheMoveAt(DialogScene& scene, const Tables::GameData& data, const Ui::DialogZones& zones, Ui::Point at,
                       bool held)
{
    const Input::InputState input;
    Ui::GameUiContext context{.world = scene.world, .random = scene.random, .input = input};
    context.texts = &*data.text;
    context.mouseX = at.x;
    context.mouseY = at.y;
    context.screen = Xga;
    const Hud::MovePorts ports{.show = {}, .zones = &zones};
    scene.world.GameUi().mouseOnUi = 0;
    scene.world.Mouse().leftHeld = held;
    const auto overlay = scene.world.Panels().overlayMode;
    const auto stepped = Hud::StepTheMoveWindow(context, scene.world.States().tables, &ports);
    scene.world.Mouse().leftHeld = false;
    return {.rowTaken = !stepped.HasValue(),
            .closed = scene.world.Panels().overlayMode != overlay,
            .mouseOnUi = scene.world.GameUi().mouseOnUi};
}

// The /move window open in `scene`, with `zones` holding `found` as its last draw left them.
void OpenTheMoveWindow(DialogScene& scene, Ui::DialogZones& zones, Ui::WindowZones found)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "move", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    zones.Set(std::move(found));
    zones.Seen(scene.world.Panels().moveOpenings);
    zones.Drawn();
}

// A skin that puts a row or the close row outside the window: the mouse on it is the window's, whether the destination
// is allowed (the first) or not (the second), so a press there does not reach the world.
TEST_F(DialogZonesTest, AMovedMoveRowOutsideTheWindowTakesTheMouse)
{
    for (const auto& [zone, index] : {std::pair{"fila", 0}, std::pair{"fila", 1}, std::pair{"cerrar", -1}})
    {
        SCOPED_TRACE(std::format("{} {}", zone, index));
        DialogScene scene(m_data);
        Ui::DialogZones zones;
        OpenTheMoveWindow(scene, zones, Moved(zone, index));
        EXPECT_EQ(StepTheMoveAt(scene, m_data, zones, {30, 430}, false).mouseOnUi, 1);
    }
}

// The panels' dialog with a yes and a no, its buttons placed as the draw places them.
void OpenThePanelsQuestion(DialogScene& scene)
{
    const auto state = std::ranges::find(Tests::DialogStates(), "panels-yes-no", &Tests::DialogState::name);
    ASSERT_NE(state, Tests::DialogStates().end());
    scene.sprites.Begin(Xga);
    scene.Open(*state);
    static_cast<void>(Ui::PlaceThePanelDialog(scene.world.Panels().delegated.panelDialog));
}

// The middle of the original's box of the button in `slot` (0 the yes, 1 the no).
Ui::Point PanelsButtonAt(const DialogScene& scene, int slot)
{
    const Ui::PanelDialogState& dialog = scene.world.Panels().delegated.panelDialog;
    const std::size_t button = slot == 0 ? Ui::PanelOkButton : Ui::PanelNoButton;
    return {dialog.buttons[button].base.x + 25, dialog.buttons[button].base.y + 9};
}

// The middle of the original's box of /move's first row (-1: of its close row).
Ui::Point MovePlaceAt(const DialogScene& scene, int row)
{
    const std::vector<Zone> zones = ZonesOfTheMoveWindow(scene.world.States().tables.moves.size(), Xga);
    const Ui::Rect box = row < 0 ? zones.back().box : zones[static_cast<std::size_t>(row)].box;
    return {box.x + 10, box.y + box.height / 2};
}

constexpr Ui::Point InTheMovedPlace{30, 430};

TEST_F(DialogZonesTest, EveryPlaceOfThePanelsDialogAndMoveIsPressedWhereItsZoneIs)
{
    for (const auto& [slot, answer] : {std::pair{0, Ui::PanelAnswerOk}, std::pair{1, Ui::PanelAnswerNo}})
    {
        SCOPED_TRACE(std::format("boton {}", slot));
        for (const bool moved : {false, true})
        {
            DialogScene scene(m_data);
            OpenThePanelsQuestion(scene);
            Ui::DialogZones zones;
            zones.Set(Moved("boton", slot));
            zones.Seen(scene.world.Panels().delegated.panelDialog.openings);
            zones.Drawn();
            scene.world.States().guild.dialogPorts.zones = &zones;
            const Ui::Point at = moved ? InTheMovedPlace : PanelsButtonAt(scene, slot);
            EXPECT_EQ(PressThePanels(scene.world, at.x, at.y),
                      moved ? std::optional<std::uint32_t>(answer) : std::nullopt);
        }
    }
    for (const auto& [zone, index] : {std::pair{"fila", 0}, std::pair{"cerrar", -1}})
    {
        SCOPED_TRACE(zone);
        for (const bool moved : {false, true})
        {
            DialogScene scene(m_data);
            Ui::DialogZones zones;
            OpenTheMoveWindow(scene, zones, Moved(zone, index));
            const Ui::Point at = moved ? InTheMovedPlace : MovePlaceAt(scene, index);
            const MoveStep step = StepTheMoveAt(scene, m_data, zones, at, true);
            // The first destination is allowed: its row takes the press. The close row closes the window.
            EXPECT_EQ(index < 0 ? step.closed : step.rowTaken, moved) << (moved ? "at the zone" : "at the original's");
        }
    }
}

TEST_F(DialogZonesTest, AMovedPanelsButtonAndMoveRowAreLitWhereTheirZonesAre)
{
    for (const int slot : {0, 1})
    {
        SCOPED_TRACE(std::format("boton {}", slot));
        DialogScene scene(m_data);
        OpenThePanelsQuestion(scene);
        Ui::DialogZones zones;
        zones.Set(Moved("boton", slot));
        zones.Seen(scene.world.Panels().delegated.panelDialog.openings);
        zones.Drawn();
        std::vector<std::string> states;
        scene.world.States().guild.dialogPorts = {};
        scene.world.States().guild.dialogPorts.zones = &zones;
        scene.world.States().guild.dialogPorts.show = [&states](const Ui::DialogView& view)
        {
            states.clear();
            for (const Ui::DialogButtonView& button : view.buttons)
                states.push_back(button.state);
        };
        const auto litAt = [&](Ui::Point at)
        {
            scene.mouse = at;
            Ui::GameHudContext context = Tests::DialogContextOf(scene);
            const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
            EXPECT_TRUE(Guild::DrawThePanelDialog(context, scene.world.Panels().delegated.panelDialog,
                                                  scene.world.States().guild)
                            .HasValue());
            return states;
        };
        std::vector<std::string> lit(2, "normal");
        EXPECT_EQ(litAt(PanelsButtonAt(scene, slot)), lit) << "at the original's box";
        lit[static_cast<std::size_t>(slot)] = "encima";
        EXPECT_EQ(litAt(InTheMovedPlace), lit) << "at the zone";
    }
    DialogScene scene(m_data);
    Ui::DialogZones zones;
    OpenTheMoveWindow(scene, zones, Moved("fila", 0));
    bool highlighted = false;
    const Hud::MovePorts ports{.show = [&highlighted](const Hud::MoveWindowView& view)
                               { highlighted = !view.rows.empty() && view.rows.front().highlighted; },
                               .zones = &zones};
    const auto litAt = [&](Ui::Point at)
    {
        scene.mouse = at;
        Ui::GameHudContext context = Tests::DialogContextOf(scene);
        const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
        Hud::ModuleStates states = Session::HudModuleStatesOf(scene.world);
        states.move = &ports;
        EXPECT_TRUE(Hud::DrawTheOverlays(context, states).HasValue());
        return highlighted;
    };
    EXPECT_FALSE(litAt(MovePlaceAt(scene, 0))) << "at the original's box";
    EXPECT_TRUE(litAt(InTheMovedPlace)) << "at the zone";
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
