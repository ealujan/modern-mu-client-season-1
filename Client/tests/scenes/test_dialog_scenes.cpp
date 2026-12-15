#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Kernel/CrywolfGlobals.h"
#include "Scenes/GameScene.h"
#include "Kernel/WorldState.h"
#include "Player/ItemSetState.h"
#include "Social/DuelView.h"
#include "Ui/Dialogs.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Ui/OldControls.h"
#include "Ui/GameDialogs.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordingFrameTarget.h"

#include <glm/ext/vector_float3.hpp>
#include <cstdint>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The game's dialogs, the panels' dialog and the /move window recorded before they move to documents (dialogs family,
// Task 1): per state and size, the quads of the piece at its point of the frame with the batch's hand-off after it
// (data/dialogs/quads.txt and handoff.txt), what it leaves besides what it draws (after.txt) and where the dialog's 3D
// item stands (items.txt). The recording was made with Client/src unchanged.
namespace
{
using Client::Tests::DialogItemsRig;
using Client::Tests::DialogPiece;
using Client::Tests::DialogScene;
using Client::Tests::DialogState;
using Client::Tests::RecordedCase;

// The vertices as a string, so that states that draw the same can be told.
std::string KeyOf(const std::vector<Client::Tests::DrawnVertex>& vertices)
{
    std::string key;
    for (const Client::Tests::DrawnVertex& vertex : vertices)
    {
        for (const std::uint32_t bits : vertex.bits)
            key += std::format("{:08x}", bits);
        for (const std::uint32_t bits : vertex.color)
            key += std::format("{:08x}", bits);
        key += vertex.texture + std::to_string(static_cast<int>(vertex.blend)) + ";";
    }
    return key;
}

std::filesystem::path DialogData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "dialogs" / name;
}

constexpr std::string_view QuadsHeader =
    "dialogs Task 1: the quads of each state of support/DialogScenes.h (the Esc menu and the notices, the boxes and\n"
    "the questions, the mix, the panels' dialog and the /move window) at 1024 x 768 and 1920 x 1080 (the /move\n"
    "window's design widths at their own screens) on the canvas of its stage (Hud), as the ported drawing at\n"
    "ca8a9f39 made them, with the batch's hand-off after each.";

constexpr std::string_view HandOffHeader =
    "dialogs Task 1 (lesson 17): the batch around each case of quads.txt: \"in\", the batch when the piece starts\n"
    "drawing in a real frame, and \"out\", the batch when the next ported piece starts (the color's four channels as\n"
    "bits, blend 0 normal 1 additive 2 opaque, alpha test, texture). The real frame (ARealFrameHandsThePieces... at "
    "1024 x 768\n"
    "and 1920 x 1080) shows them:\n"
    "- the dialogs' \"in\" is read at the duel request's port, which every frame calls right before the dialogs' "
    "stage\n"
    "  (0x637696): the old windows' tint (1; 0.95; 0.75), alpha blend;\n"
    "- the panels' dialog (step 18 of the HUD's stage, 0x660830) is read at its own turn in 0x6579e0: white, opaque;\n"
    "- /move (the overlays, 0x6376bb) and the dialog's item (0x6376dc) have no seam in the frame: their \"in\" is "
    "derived\n"
    "  from the stage before, the dialogs' (the stages between draw nothing in a quiet frame), and the real frame "
    "draws\n"
    "  /move's art quad for quad from it (the item is 3D and is not played in a real frame);\n"
    "- the \"out\" of the panels' dialog is the Crywolf notice's first quad (step 21, the first of steps 19 to 31 "
    "that\n"
    "  draws once it is turned on) and /move's is the set label's; the dialogs' next piece, the tooltips, is turned "
    "on\n"
    "  only by the bar's skill hover, so it is read where a quiet frame always draws after the dialogs: the cursor.\n"
    "  Each is compared by blend, alpha test, texture and color.";

constexpr std::string_view AfterHeader =
    "dialogs Task 1: per state and size, what the ported drawing at ca8a9f39 left besides its quads: the rand() state\n"
    "after it, the dialogs' globals (0x7d3a10c and 0x7d3a110, the buttons, the page, 0x6c932e, the panels' dialog, "
    "the\n"
    "EDITs and their draw counters, the click the frame still holds, the bundle list's frame, the overlay mode), the\n"
    "last text measure (0x77f31b8, 0x77f31bc), the DC's font and text colors, the bytes of each text it drew (hex, in\n"
    "draw order), whether the draw stopped and the first quad of the piece that follows it in the frame (the "
    "tooltips,\n"
    "the event time, the set label or the cursor), drawn by that piece's own function on what the batch was left.";

constexpr std::string_view ItemsHeader =
    "dialogs Task 1: where the dialog's 3D item stands in each state of the item's piece, at both sizes: the origin "
    "of\n"
    "each triangle it drew (the float bits) and the rand() and the angles after it.";

class DialogScenesTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // What one state draws on one screen: its vertices and hand-off, its after line and, for the item's piece, its
    // lines.
    struct Played
    {
        RecordedCase quads;
        std::string after;
        std::string handOff;
        Client::Tests::DialogNextQuad next;
        std::vector<std::string> items;
        bool stopped = false;
    };

    Played Play(const DialogState& state, Client::Core::PixelSize screen)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(screen);
        scene.Open(state);
        const Client::Tests::BatchHandOff in = Client::Tests::HandOffOf(scene.sprites);
        DialogItemsRig rig;
        const auto drawn = Client::Tests::DrawTheDialogPiece(scene, state, &rig);
        Played played;
        played.stopped = !drawn.HasValue();
        played.quads = RecordedCase{.name = state.name,
                                    .screen = screen,
                                    .vertices = Client::Tests::VerticesOf(
                                        scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                        { return Client::Tests::DialogTextureName(scene.store, slot); }),
                                    .handOff = Client::Tests::HandOffOf(scene.sprites)};
        played.handOff = Client::Tests::HandOffLineOf(state, screen, in, played.quads.handOff);
        played.after = Client::Tests::DialogAfterLine(scene, state, screen, drawn);
        played.next = Client::Tests::DialogNextQuadOf(scene, state);
        played.after += " | " + played.next.text;
        if (state.piece == DialogPiece::Item)
        {
            played.items.push_back(std::format("case {} {}x{}", state.name, screen.width, screen.height));
            for (const glm::vec3& origin : rig.TriangleOrigins())
                played.items.push_back(
                    std::format("origin {:08x} {:08x} {:08x}", std::bit_cast<std::uint32_t>(origin.x),
                                std::bit_cast<std::uint32_t>(origin.y), std::bit_cast<std::uint32_t>(origin.z)));
            const glm::vec3 angles = scene.world.Hud().uiItemAngles;
            played.items.push_back(std::format("after rand={:08x} angles {:08x} {:08x} {:08x}", scene.random.State(),
                                               std::bit_cast<std::uint32_t>(angles.x),
                                               std::bit_cast<std::uint32_t>(angles.y),
                                               std::bit_cast<std::uint32_t>(angles.z)));
        }
        return played;
    }

    std::vector<Played> PlayEverything()
    {
        std::vector<Played> everything;
        for (const DialogState& state : Client::Tests::DialogStates())
        {
            for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
                everything.push_back(Play(state, screen));
        }
        return everything;
    }

    Client::Tables::GameData m_data;
};

// Every state at its sizes draws the quads and leaves the batch as recorded before the dialogs move.
TEST_F(DialogScenesTest, TheRecordedDialogQuadsAreTodays)
{
    std::vector<RecordedCase> drawn;
    for (Played& played : PlayEverything())
        drawn.push_back(std::move(played.quads));
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(DialogData("quads.txt"), drawn, QuadsHeader);
        Client::Tests::FailBecauseRecorded(DialogData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
    }
}

// The batch each state starts from and hands over (handoff.txt): "in" and "out", per state and size.
TEST_F(DialogScenesTest, TheBatchIsHandedOverAsRecorded)
{
    std::vector<std::string> lines;
    for (Played& played : PlayEverything())
        lines.push_back(std::move(played.handOff));
    for (const std::string& differ : Client::Tests::CompareOrRecord(DialogData("handoff.txt"), lines, HandOffHeader))
        ADD_FAILURE() << differ;
}

// Every state at its sizes leaves the rand(), the dialogs' globals, the measure and the DC as the ported drawing did.
TEST_F(DialogScenesTest, TheDialogsLeaveTheRandTheGlobalsAndTheDcAsTheyWere)
{
    std::vector<std::string> lines;
    for (Played& played : PlayEverything())
        lines.push_back(std::move(played.after));
    for (const std::string& differ : Client::Tests::CompareOrRecord(DialogData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}

// The dialog's 3D item stands where the ported code put it: the same origins in the same order, the same rand() and
// the same angles.
TEST_F(DialogScenesTest, TheDialogItemStandsWhereItStood)
{
    std::vector<std::string> lines;
    for (Played& played : PlayEverything())
    {
        for (std::string& line : played.items)
            lines.push_back(std::move(line));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DialogData("items.txt"), lines, ItemsHeader))
        ADD_FAILURE() << differ;
}

// Which states stop in the original's draw: the cape of another layer, and no other.
TEST_F(DialogScenesTest, OnlyTheCutStatesStop)
{
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        // A cape of another layer leaves the title's buffer unwritten (0x6327eb); the others draw.
        const bool cut = state.name == "mix-title-0x98-kind-28-cape-2" || state.name == "mix-title-0x98-kind-28-cape-5";
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
            EXPECT_EQ(Play(state, screen).stopped, cut) << state.name;
    }
}

// Lesson 13: a state that names a hover, a press or a lit caret draws other quads than its plain twin, at each of its
// sizes. The twins are named by the states (DialogState::twin), and exist.
TEST_F(DialogScenesTest, EveryHoveredPressedOrLitStateDiffersFromItsPlainTwin)
{
    std::size_t checked = 0;
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        if (state.twin.empty())
            continue;
        const auto twin = std::ranges::find_if(Client::Tests::DialogStates(),
                                               [&state](const DialogState& other) { return other.name == state.twin; });
        ASSERT_NE(twin, Client::Tests::DialogStates().end()) << state.name << " names a twin that is not a state";
        EXPECT_EQ(Client::Tests::DialogScreensOf(*twin), Client::Tests::DialogScreensOf(state)) << state.name;
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
        {
            const Played lit = Play(state, screen);
            const Played plain = Play(*twin, screen);
            EXPECT_NE(lit.quads.vertices, plain.quads.vertices)
                << state.name << " draws what " << state.twin << " draws on " << screen.width << " x " << screen.height;
            ++checked;
        }
    }
    RecordProperty("pairs", static_cast<int>(checked));
    EXPECT_GT(checked, 100u);
}

// States through the game's openers (lesson 15): what an opener writes is what the state holds before the step or the
// mouse moves anything.
TEST_F(DialogScenesTest, TheStatesHoldWhatTheOpenersWrite)
{
    const auto opened = [this](std::string_view name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        auto scene = std::make_unique<DialogScene>(m_data);
        scene->sprites.Begin(Client::Core::PixelSize{1024, 768});
        if (found != Client::Tests::DialogStates().end())
            scene->Open(*found);
        return scene;
    };
    // 0x9a: the buttons at y 0x78, in the states (1, 3), on a frame of four rows.
    const auto chaosCastle = opened("question-9a-item-ff-kind-0");
    const Client::Ui::DialogBoxState& castle = chaosCastle->world.DialogBox();
    EXPECT_EQ(castle.buttons[0].y, 0x78);
    EXPECT_EQ(castle.buttons[1].y, 0x78);
    EXPECT_EQ(castle.buttons[0].state, 1);
    EXPECT_EQ(castle.buttons[1].state, 3);
    // 0xa8: the three buttons, the third in state 5.
    const auto luck = opened("question-a8");
    EXPECT_EQ(luck->world.DialogBox().thirdButton.state, 5);
    EXPECT_EQ(luck->world.DialogBox().buttons[0].state, 1);
    // 0x91 in price mode: the price EDIT as PersonalShopWindow builds it, not the title's.
    const auto price = opened("shop-price-typed");
    const Client::Ui::OldEdit& edit = price->world.ChatInput().dialogEdit;
    EXPECT_EQ(edit.base.x, 0x125);
    EXPECT_EQ(edit.base.width, 0x3c);
    EXPECT_EQ(edit.filter, 9);
    EXPECT_EQ(price->world.PersonalShop().dialogMode, 2);
    // A warning opens with the buttons (1, 3), hovered it is (2, 3) or (1, 4): the states 1 to 4 and no others.
    EXPECT_EQ(opened("warning-94-kind-0")->world.DialogBox().buttons[1].state, 3);
    EXPECT_EQ(opened("warning-94-kind-0-yes-hovered")->world.DialogBox().buttons[0].state, 2);
    EXPECT_EQ(opened("warning-94-kind-0-no-hovered")->world.DialogBox().buttons[1].state, 4);
    // The shop has no state without a mode: the opener leaves 0x91 shut for it.
    for (const DialogState& state : Client::Tests::DialogStates())
        EXPECT_NE(state.name, "shop-no-mode");
}

// The warnings' hovered states put the mouse inside the button by the step's own edges (OverTheWarningButton in
// GameDialogSteps.cpp: [x + 0xd5, x + w + 0xd5] × [y + 0x64, y + h + 0x64], 0xd2 in 0xa3), so that a real frame's step
// leaves the buttons as the state writes them (Minor 5, lesson 14).
TEST_F(DialogScenesTest, TheWarningsHoveredStatesHaveTheMouseInsideTheButton)
{
    std::size_t checked = 0;
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        const bool yes = state.name.ends_with("-yes-hovered");
        const bool no = state.name.ends_with("-no-hovered");
        const bool warning = state.name.starts_with("warning-") || state.name.starts_with("question-");
        if (!warning || (!yes && !no) || state.name.starts_with("question-a8"))
            continue;
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(state);
        const Client::Ui::DialogButton& button = scene.world.DialogBox().buttons[yes ? 0 : 1];
        const int top = scene.world.Dialogs().current == Client::Ui::ServerTimeDialog ? 0xd2 : 0x64;
        EXPECT_GE(scene.mouse.x, button.x + 0xd5) << state.name;
        EXPECT_LE(scene.mouse.x, button.x + button.width + 0xd5) << state.name;
        EXPECT_GE(scene.mouse.y, button.y + top) << state.name;
        EXPECT_LE(scene.mouse.y, button.y + button.height + top) << state.name;
        EXPECT_EQ(button.state, yes ? 2 : 4) << state.name;
        ++checked;
    }
    EXPECT_GE(checked, 18u);
}

// The event boxes are opened by the 0x93 packet (R13): the OK button the packet writes is drawn and the results it
// copies are in the rows; 0xa9's and 0xaa's rows are in the recording (their Text.bmd records are made, because the
// data's are empty).
TEST_F(DialogScenesTest, TheEventBoxesAndTheNoticeRowsAreRecorded)
{
    const auto played = [this](std::string_view name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        auto scene = std::make_unique<DialogScene>(m_data);
        scene->sprites.Begin(Client::Core::PixelSize{1024, 768});
        if (found != Client::Tests::DialogStates().end())
            scene->Open(*found);
        const auto drawn = Client::Tests::DrawTheDialogPiece(*scene, *found);
        EXPECT_TRUE(drawn.HasValue()) << name;
        return scene;
    };
    const auto okButtonQuads = [](const DialogScene& scene)
    {
        const auto quads =
            Client::Tests::VerticesOf(scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                      { return Client::Tests::DialogTextureName(scene.store, slot); });
        return std::ranges::count_if(quads, [](const Client::Tests::DrawnVertex& vertex)
                                     { return vertex.texture.find("\\ok") != std::string::npos; });
    };
    const auto devil = played("event-8b-devil-square");
    EXPECT_EQ(devil->world.Dialogs().current, 0x8b);
    EXPECT_EQ(devil->world.DialogBox().buttons[0].y, 0x104);
    EXPECT_GT(devil->world.DialogBox().buttons[0].state, 0);
    EXPECT_GT(okButtonQuads(*devil), 0);
    // The own record (the first) goes in the last row; the ranking's names are drawn.
    const std::string drawnTexts =
        DialogAfterLine(*devil, *Client::Tests::DialogStates().begin(), Client::Core::PixelSize{1024, 768}, {});
    EXPECT_NE(drawnTexts.find("d1616e64fa"), std::string::npos);
    EXPECT_EQ(played("event-97-blood-castle-won")->world.Dialogs().current, 0x97);
    EXPECT_EQ(played("event-97-blood-castle-won")->world.DialogBox().buttons[0].y, 0x82);
    EXPECT_EQ(played("event-9b-chaos-castle-won")->world.Dialogs().current, 0x9b);
    EXPECT_GT(okButtonQuads(*played("event-9b-chaos-castle-lost")), 0);
    for (const std::string_view name : {"question-a9-kind-0", "question-aa"})
    {
        const auto scene = played(name);
        const std::string after =
            DialogAfterLine(*scene, *Client::Tests::DialogStates().begin(), Client::Core::PixelSize{1024, 768}, {});
        EXPECT_EQ(after.find("texts=-"), std::string::npos) << name;
    }
}

// Lesson 13: two states that draw the same quads, start from and hand over the same batch and leave the same globals
// are the same state, and the name that follows the first says so (`sameAs`). Each sameAs names a state that is
// identical at every size, and every identical group names its first.
TEST_F(DialogScenesTest, StatesThatAreByteIdenticalSayTheyAre)
{
    const auto withoutName = [](const std::string& line, const DialogState& state)
    { return line.substr(state.name.size() + 1); };
    std::map<std::string, std::vector<const DialogState*>> groups;
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        std::string key;
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
        {
            const Played played = Play(state, screen);
            key += KeyOf(played.quads.vertices);
            key += withoutName(played.handOff, state) + withoutName(played.after, state);
        }
        groups[key].push_back(&state);
    }
    std::size_t repeated = 0;
    for (const auto& [key, states] : groups)
    {
        for (std::size_t at = 1; at < states.size(); ++at)
        {
            const bool named =
                std::ranges::any_of(states, [&](const DialogState* other)
                                    { return other != states[at] && other->name == states[at]->sameAs; });
            EXPECT_TRUE(named) << states[at]->name << " draws what " << states[0]->name
                               << " draws and does not say so (sameAs)";
            ++repeated;
        }
    }
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        if (state.sameAs.empty())
            continue;
        const auto group = std::ranges::find_if(
            groups, [&](const auto& entry) { return std::ranges::find(entry.second, &state) != entry.second.end(); });
        ASSERT_NE(group, groups.end());
        EXPECT_TRUE(std::ranges::any_of(group->second, [&](const DialogState* other)
                                        { return other != &state && other->name == state.sameAs; }))
            << state.name << " says it is " << state.sameAs << " and it is not";
    }
    RecordProperty("sameAs", static_cast<int>(repeated));
}

// The caret's blink is pinned (the cursor is inside the text, so that a caret is drawn in the on half only) for the
// number boxes and the money box, and the paged arrows spend the click only where they work (Q-C553).
TEST_F(DialogScenesTest, TheCaretBlinksAndTheArrowsSpendTheClickAsRecorded)
{
    const auto afterOf = [this](std::string_view name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        return Play(*found, Client::Core::PixelSize{1024, 768}).after;
    };
    const auto quadsOf = [this](std::string name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [&name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        return Play(*found, Client::Core::PixelSize{1024, 768}).quads.vertices;
    };
    for (const std::string_view pair : {"number-7d-typed-caret", "number-95-typed-caret", "money-typed-caret"})
    {
        const auto on = quadsOf(std::format("{}-on", pair));
        const auto off = quadsOf(std::format("{}-off", pair));
        // The caret is one more quad in the on half.
        EXPECT_GT(on.size(), off.size()) << pair;
    }
    EXPECT_NE(afterOf("paged-middle-left-pressed").find("click=0"), std::string::npos);
    EXPECT_NE(afterOf("paged-first-left-pressed-at-the-limit").find("click=1"), std::string::npos);
    EXPECT_NE(afterOf("paged-middle-left-hovered").find("click=0"), std::string::npos);
}

// Ruling R5: the bytes of each drawn text are in the recording, because the fake letters hold only their lengths: two
// states whose texts are as long as each other still differ in after.txt.
TEST_F(DialogScenesTest, TheDrawnTextsAreRecordedByTheirBytes)
{
    const auto afterOf = [this](std::string_view name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        return Play(*found, Client::Core::PixelSize{1024, 768}).after;
    };
    const std::string korean = afterOf("ok-90");
    const std::string disconnect = afterOf("ok-70");
    EXPECT_NE(korean.find("texts="), std::string::npos);
    // 0x90's fixed Korean line is not 0x70's text, though both draw one text of the same length.
    EXPECT_NE(korean.substr(korean.find("texts=")), disconnect.substr(disconnect.find("texts=")));
    // The inviter's name is Windows-1252 bytes: N with a tilde is 0xd1.
    EXPECT_NE(afterOf("party-invitation").find("d1616e64fa"), std::string::npos);
}

// What a real frame hands the dialogs (lesson 3) and what it gets back (lesson 17): the art quads of each piece, in the
// frame of a game scene as Main makes it, are the quads the harness draws, with the same blend, alpha test and colors,
// the batch the dialogs, the panels' dialog and /move start from is read at a seam of the frame, and the first quad of
// the piece that comes next is the one the harness draws after its piece.
struct ArtQuad
{
    std::uint16_t slot = 0;
    Client::Render::BlendMode blend = Client::Render::BlendMode::Alpha;
    bool alphaTest = true;
    std::array<Client::Render::SpriteVertex, 6> vertices{};
};

// A text's slot is one the text cache hands out; the real frame holds its texts as texts, not as quads.
bool IsArt(const std::optional<Client::Render::TextureSlot>& texture)
{
    return !texture.has_value() || texture->value < Client::Render::FirstTextTextureSlot.value ||
           texture->value >= Client::Render::FirstTextTextureSlot.value + Client::Render::TextTextureSlotCount;
}

ArtQuad ArtQuadOf(const std::optional<Client::Render::TextureSlot>& texture, Client::Render::BlendMode blend,
                  bool alphaTest, const Client::Render::SpriteVertex* vertices)
{
    ArtQuad quad{
        .slot = texture.has_value() ? texture->value : std::uint16_t{0}, .blend = blend, .alphaTest = alphaTest};
    std::copy_n(vertices, 6, quad.vertices.begin());
    return quad;
}

std::vector<ArtQuad> ArtQuadsOfTheBatch(const Client::Render::SpriteBatch& batch)
{
    std::vector<ArtQuad> quads;
    for (const Client::Render::DrawCommand& command : batch.Commands())
    {
        if (!IsArt(command.texture))
            continue;
        for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
            quads.push_back(ArtQuadOf(command.texture, command.blend, command.alphaTest, &batch.Vertices()[first]));
    }
    return quads;
}

bool SameVertices(const std::array<Client::Render::SpriteVertex, 6>& left,
                  const std::array<Client::Render::SpriteVertex, 6>& right)
{
    return std::ranges::equal(left, right,
                              [](const Client::Render::SpriteVertex& have, const Client::Render::SpriteVertex& want)
                              {
                                  return std::bit_cast<std::uint32_t>(have.x) == std::bit_cast<std::uint32_t>(want.x) &&
                                         std::bit_cast<std::uint32_t>(have.y) == std::bit_cast<std::uint32_t>(want.y) &&
                                         std::bit_cast<std::uint32_t>(have.u) == std::bit_cast<std::uint32_t>(want.u) &&
                                         std::bit_cast<std::uint32_t>(have.v) == std::bit_cast<std::uint32_t>(want.v) &&
                                         have.color == want.color;
                              });
}

bool SameEvent(const Client::Tests::FrameEvent& left, const Client::Tests::FrameEvent& right)
{
    if (left.kind != right.kind)
        return false;
    if (left.kind != Client::Tests::FrameEvent::Kind::Quad)
        return true;
    return left.texture == right.texture && left.blend == right.blend && left.alphaTest == right.alphaTest &&
           SameVertices(left.vertices, right.vertices);
}

// The events that `with` has and `without` has not: what lies between their common start and their common end.
std::vector<Client::Tests::FrameEvent> EventsBetween(const std::vector<Client::Tests::FrameEvent>& with,
                                                     const std::vector<Client::Tests::FrameEvent>& without)
{
    const std::size_t shortest = std::min(with.size(), without.size());
    std::size_t start = 0;
    while (start < shortest && SameEvent(with[start], without[start]))
        ++start;
    std::size_t end = 0;
    while (end < shortest - start && SameEvent(with[with.size() - 1 - end], without[without.size() - 1 - end]))
        ++end;
    return {with.begin() + static_cast<std::ptrdiff_t>(start), with.end() - static_cast<std::ptrdiff_t>(end)};
}

// Stands in the panels' dialog's turn of the HUD's frame (0x6579e0, step 18) in the world's panel table: it notes the
// batch the dialog starts from and gives the turn to the dialog that was there.
class PanelDialogSeam final : public Client::Ui::IPanelDialog
{
public:
    PanelDialogSeam(Client::Kernel::WorldState& world, std::function<void()> seen)
        : m_world(world), m_inner(world.PanelTable().Dialog()), m_seen(std::move(seen))
    {
        m_world.PanelTable().RegisterTheDialog(this);
    }
    ~PanelDialogSeam() override
    {
        m_world.PanelTable().RegisterTheDialog(m_inner);
    }
    PanelDialogSeam(const PanelDialogSeam&) = delete;
    PanelDialogSeam& operator=(const PanelDialogSeam&) = delete;
    PanelDialogSeam(PanelDialogSeam&&) = delete;
    PanelDialogSeam& operator=(PanelDialogSeam&&) = delete;

    [[nodiscard]] Client::Core::Expected<bool, std::string> Answer(Client::Ui::PanelDialogOwner owner,
                                                                   std::uint32_t reason) override
    {
        return m_inner->Answer(owner, reason);
    }
    [[nodiscard]] Client::Core::Expected<void, std::string>
    StepTheDialog(const Client::Ui::GameUiContext& frame) override
    {
        return m_inner->StepTheDialog(frame);
    }
    [[nodiscard]] Client::Core::Expected<void, std::string> DrawTheDialog(Client::Ui::GameHudContext& context) override
    {
        m_seen();
        return m_inner->DrawTheDialog(context);
    }

private:
    Client::Kernel::WorldState& m_world;
    Client::Ui::IPanelDialog* m_inner;
    std::function<void()> m_seen;
};

class DialogFrames : public Client::Tests::GuiScene
{
public:
    explicit DialogFrames(Client::Core::PixelSize screen) : GuiScene(screen) {}

protected:
    // The set label after /move needs ItemSetOption.bmd.
    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &Client::Tests::SetLabelTables().options};
    }

    struct Opened
    {
        std::vector<Client::Tests::FrameEvent> events;
        // The batch at the duel request's port (the dialogs' start) and at the panels' dialog's turn.
        Client::Tests::BatchHandOff in{};
        bool seen = false;
        Client::Tests::BatchHandOff panelIn{};
        bool panelSeen = false;
    };

    // The scene's windows shut and the next piece's triggers off, so that each frame starts from the same world.
    void ShutTheWindows()
    {
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->DialogBox() = Client::Ui::DialogBoxState{};
        m_world->Panels().delegated.panelDialog = Client::Ui::PanelDialogState{};
        m_world->Panels().overlayMode = 0;
        m_world->GameUi().skillTooltip = 0;
        m_world->Crywolf().ui.message = -1;
        m_world->ItemSets().byte9305 = 0;
        m_world->States().events.eventObject.reset();
    }

    // One frame with `state` opened (none: the windows shut), the mouse where `mouse` is (the state's, when it opens
    // one), with the next piece's trigger on if `next`. The batch is read at the duel request's port, which every
    // frame calls once, right before the dialogs' stage, and at the panels' dialog's turn.
    Opened FrameOf(const Client::Tables::GameData& data, const DialogState* state,
                   std::optional<Client::Ui::Point> mouse, bool next, Client::Render::Canvas canvas,
                   Client::Ui::Point* mouseOut = nullptr)
    {
        ShutTheWindows();
        Client::Tests::DialogSetup setup{.world = *m_world, .data = data, .measure = m_letters, .screen = Screen()};
        if (state != nullptr)
        {
            // An opener that is a packet needs the map of its event; the frame goes on in the scene's own.
            const auto map = m_world->CurrentMap();
            state->open(setup);
            m_world->CurrentMap() = map;
        }
        if (mouse.has_value())
            setup.mouse = *mouse;
        if (mouseOut != nullptr)
            *mouseOut = setup.mouse;
        if (next && state != nullptr)
            Client::Tests::PrepareTheNextPiece(*m_world, state->piece);
        Opened opened;
        auto& ports = m_world->States().social.duelPorts;
        const auto before = ports.show;
        ports.show = [&](Client::Social::DuelLayer layer, const Client::Social::DuelView& view)
        {
            if (layer == Client::Social::DuelLayer::Request && !opened.seen)
            {
                opened.in = Client::Tests::HandOffOf(m_target.Sprites());
                opened.seen = true;
            }
            if (before)
                before(layer, view);
        };
        const PanelDialogSeam seam(*m_world,
                                   [&]
                                   {
                                       opened.panelIn = Client::Tests::HandOffOf(m_target.Sprites());
                                       opened.panelSeen = true;
                                   });
        static_cast<void>(Play(Client::Tests::ScenePress{
            .gesture = Client::Tests::Gesture::Hover,
            .canvas = canvas,
            .reference = {static_cast<float>(setup.mouse.x), static_cast<float>(setup.mouse.y)},
            .note = state != nullptr ? state->name : std::string("baseline")}));
        ports.show = before;
        opened.events = m_target.frames.back().events;
        return opened;
    }

    // `name` in the scene's real frame and in the harness: its art quads, the batch it starts from and the first quad
    // of the piece that follows it.
    void ExpectTheRealFrameDrawsWhatWasRecorded(std::string_view name)
    {
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const Client::Tables::GameData data = std::move(loaded).Value();
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        ASSERT_NE(found, Client::Tests::DialogStates().end()) << name;
        SCOPED_TRACE(std::string(name));

        DialogScene harness(data);
        harness.sprites.Begin(Screen());
        harness.Open(*found);
        const Client::Tests::BatchHandOff harnessIn = Client::Tests::HandOffOf(harness.sprites);
        ASSERT_TRUE(Client::Tests::DrawTheDialogPiece(harness, *found).HasValue());
        const std::vector<ArtQuad> recorded = ArtQuadsOfTheBatch(harness.sprites);
        static_cast<void>(Client::Tests::DialogAfterLine(harness, *found, Screen(), {}));
        const Client::Tests::DialogNextQuad harnessNext = Client::Tests::DialogNextQuadOf(harness, *found);

        Client::Ui::Point mouse;
        // The mouse is in the units of the canvas the piece is drawn on: /move is on the left edge.
        const Client::Render::Canvas canvas =
            found->piece == DialogPiece::Move ? Client::Render::Canvas::Left : Client::Render::Canvas::Hud;
        const Opened with = FrameOf(data, &*found, std::nullopt, false, canvas, &mouse);
        const Opened without = FrameOf(data, nullptr, mouse, false, canvas);
        std::vector<ArtQuad> real;
        for (const Client::Tests::FrameEvent& event : EventsBetween(with.events, without.events))
        {
            if (event.kind == Client::Tests::FrameEvent::Kind::Quad && IsArt(event.texture))
                real.push_back(ArtQuadOf(event.texture, event.blend, event.alphaTest, event.vertices.data()));
        }
        ASSERT_FALSE(recorded.empty());
        ASSERT_EQ(real.size(), recorded.size());
        for (std::size_t quad = 0; quad < real.size(); ++quad)
        {
            SCOPED_TRACE(std::format("quad {}", quad));
            EXPECT_EQ(real[quad].slot, recorded[quad].slot);
            EXPECT_EQ(real[quad].blend, recorded[quad].blend);
            EXPECT_EQ(real[quad].alphaTest, recorded[quad].alphaTest);
            EXPECT_TRUE(SameVertices(real[quad].vertices, recorded[quad].vertices));
        }

        // What the piece starts from: the seam of the frame, where there is one.
        if (found->piece == DialogPiece::Dialogs)
        {
            EXPECT_TRUE(with.seen);
            EXPECT_EQ(with.in, harnessIn);
        }
        if (found->piece == DialogPiece::PanelDialog)
        {
            EXPECT_TRUE(with.panelSeen);
            EXPECT_EQ(with.panelIn, harnessIn);
        }

        // What the next piece gets. The panels' dialog is followed by the Crywolf notice, /move by the set label (the
        // scene is given the table): each is turned on in a second frame, and its first quad is the one that frame has
        // and the first does not. The dialogs are followed by the tooltips, which only a hover of the bar's skills
        // turns on, so their batch is read where the frame always draws after them, with the stages between drawing
        // nothing: the cursor, the last quad of the frame.
        Client::Tests::DialogNextQuad expected;
        std::optional<Client::Tests::FrameEvent> got;
        if (found->piece == DialogPiece::Dialogs)
        {
            DialogScene afterwards(data);
            afterwards.sprites.Begin(Screen());
            afterwards.Open(*found);
            ASSERT_TRUE(Client::Tests::DrawTheDialogPiece(afterwards, *found).HasValue());
            expected = Client::Tests::DialogCursorQuadOf(afterwards);
            const auto quad = std::ranges::find_if(with.events.rbegin(), with.events.rend(),
                                                   [](const Client::Tests::FrameEvent& event)
                                                   { return event.kind == Client::Tests::FrameEvent::Kind::Quad; });
            ASSERT_NE(quad, with.events.rend());
            got = *quad;
        }
        else
        {
            const Opened onward = FrameOf(data, &*found, mouse, true, canvas);
            const std::vector<Client::Tests::FrameEvent> nextEvents = EventsBetween(onward.events, with.events);
            const auto first = std::ranges::find_if(nextEvents, [](const Client::Tests::FrameEvent& event)
                                                    { return event.kind == Client::Tests::FrameEvent::Kind::Quad; });
            ASSERT_NE(first, nextEvents.end());
            expected = harnessNext;
            got = *first;
        }
        ASSERT_TRUE(expected.drawn);
        // The batch the quad went out with: blend, alpha test, whether it is textured and its color (the alpha of a
        // notice's banner is its animation).
        EXPECT_EQ(got->blend, expected.blend);
        EXPECT_EQ(got->alphaTest, expected.alphaTest);
        EXPECT_EQ(got->texture.has_value(), expected.texture.has_value());
        EXPECT_EQ(got->vertices[0].color.red, expected.vertices[0].color.red);
        EXPECT_EQ(got->vertices[0].color.green, expected.vertices[0].color.green);
        EXPECT_EQ(got->vertices[0].color.blue, expected.vertices[0].color.blue);
    }

    void ExpectTheFramesOfThePieces()
    {
        for (const std::string_view name :
             {"menu-row-1-hovered", "ok-70", "ok-70-hovered", "party-invitation-yes-hovered",
              "trade-request-no-hovered", "number-7d-typed-caret-on", "money-mark-1-typed", "chaos-mode-first-hovered",
              "jewel-menu-unmix-hovered", "jewel-choice-soul", "event-8b-devil-square-ok-hovered",
              "event-97-blood-castle-won", "question-a9-kind-0", "question-aa", "warning-94-kind-0-yes-hovered",
              "panels-ok-hovered", "panels-yes-no", "move", "move-allowed-hovered"})
            ExpectTheRealFrameDrawsWhatWasRecorded(name);
    }
};

class DialogFramesAt1024 : public DialogFrames
{
public:
    DialogFramesAt1024() : DialogFrames(Client::Core::PixelSize{1024, 768}) {}
};

class DialogFramesAt1920 : public DialogFrames
{
public:
    DialogFramesAt1920() : DialogFrames(Client::Core::PixelSize{1920, 1080}) {}
};

TEST_F(DialogFramesAt1024, ARealFrameHandsThePiecesWhatTheHarnessDrawsAndGetsWhatItLeaves)
{
    ExpectTheFramesOfThePieces();
}

TEST_F(DialogFramesAt1920, ARealFrameHandsThePiecesWhatTheHarnessDrawsAndGetsWhatItLeaves)
{
    ExpectTheFramesOfThePieces();
}
} // namespace
