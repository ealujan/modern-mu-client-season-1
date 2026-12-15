#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/Dialogs.h"
#include "Ui/OldControls.h"
#include "Ui/GameDialogs.h"
#include "support/DialogPresses.h"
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
    "dialogs Task 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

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
        std::vector<std::string> items;
        bool stopped = false;
    };

    Played Play(const DialogState& state, Client::Core::PixelSize screen)
    {
        DialogScene scene(m_data);
        scene.sprites.Begin(screen);
        scene.Open(state);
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
        played.after = Client::Tests::DialogAfterLine(scene, state, screen, drawn);
        played.after += " | " + Client::Tests::DialogNextQuadOf(scene, state);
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
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(DialogData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(DialogData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(DialogData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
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

// What a real frame hands the dialogs (lesson 3): the art quads of the dialogs, in the frame of a game scene as Main
// makes it, are the quads the harness draws from a fresh batch, with the same blend and alpha test. The slots are the
// dialogs' own (Message_box, ok, ok2, the no, Message_box1 and Message_box2).
struct ArtQuad
{
    std::uint16_t slot = 0;
    Client::Render::BlendMode blend = Client::Render::BlendMode::Alpha;
    bool alphaTest = true;
    std::array<Client::Render::SpriteVertex, 6> vertices{};
};

bool IsDialogArt(const std::optional<Client::Render::TextureSlot>& texture)
{
    return texture.has_value() &&
           ((texture->value >= 0xf0 && texture->value <= 0xf4) || texture->value == 0xfb || texture->value == 0xfc);
}

std::vector<ArtQuad> ArtQuadsOfTheBatch(const Client::Render::SpriteBatch& batch)
{
    std::vector<ArtQuad> quads;
    for (const Client::Render::DrawCommand& command : batch.Commands())
    {
        if (!IsDialogArt(command.texture))
            continue;
        for (std::size_t first = command.firstVertex; first < command.firstVertex + command.vertexCount; first += 6)
        {
            ArtQuad quad{.slot = command.texture->value, .blend = command.blend, .alphaTest = command.alphaTest};
            std::ranges::copy_n(batch.Vertices().begin() + static_cast<std::ptrdiff_t>(first), 6,
                                quad.vertices.begin());
            quads.push_back(quad);
        }
    }
    return quads;
}

std::vector<ArtQuad> ArtQuadsOfTheFrame(const Client::Tests::RecordedFrame& frame)
{
    std::vector<ArtQuad> quads;
    for (const Client::Tests::FrameEvent& event : frame.events)
    {
        if (event.kind == Client::Tests::FrameEvent::Kind::Quad && IsDialogArt(event.texture))
            quads.push_back(ArtQuad{.slot = event.texture->value,
                                    .blend = event.blend,
                                    .alphaTest = event.alphaTest,
                                    .vertices = event.vertices});
    }
    return quads;
}

class DialogFrames : public Client::Tests::GuiScene
{
public:
    explicit DialogFrames(Client::Core::PixelSize screen) : GuiScene(screen) {}

protected:
    // `name` opened in the scene's world, one frame played with the mouse where the state puts it: the frame's art
    // quads of the dialogs are the harness's for the same state.
    void ExpectTheFrameDrawsWhatWasRecorded(std::string_view name)
    {
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const Client::Tables::GameData data = std::move(loaded).Value();
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        ASSERT_NE(found, Client::Tests::DialogStates().end()) << name;

        DialogScene harness(data);
        harness.sprites.Begin(Screen());
        harness.Open(*found);
        ASSERT_TRUE(Client::Tests::DrawTheDialogPiece(harness, *found).HasValue());
        const std::vector<ArtQuad> recorded = ArtQuadsOfTheBatch(harness.sprites);

        Client::Tests::DialogSetup setup{.world = *m_world, .data = data, .measure = m_letters, .screen = Screen()};
        // One scene plays every state: the dialog the last one left would make PushDialog wait.
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->DialogBox() = Client::Ui::DialogBoxState{};
        found->open(setup);
        static_cast<void>(Play(Client::Tests::ScenePress{
            .gesture = Client::Tests::Gesture::Hover,
            .canvas = Client::Render::Canvas::Hud,
            .reference = {static_cast<float>(setup.mouse.x), static_cast<float>(setup.mouse.y)},
            .note = std::string(name)}));
        const std::vector<ArtQuad> real = ArtQuadsOfTheFrame(m_target.frames.back());
        ASSERT_FALSE(recorded.empty()) << name;
        ASSERT_EQ(real.size(), recorded.size()) << name;
        for (std::size_t quad = 0; quad < real.size(); ++quad)
        {
            SCOPED_TRACE(std::format("{} quad {}", name, quad));
            EXPECT_EQ(real[quad].slot, recorded[quad].slot);
            EXPECT_EQ(real[quad].blend, recorded[quad].blend);
            EXPECT_EQ(real[quad].alphaTest, recorded[quad].alphaTest);
            for (std::size_t vertex = 0; vertex < 6; ++vertex)
            {
                const Client::Render::SpriteVertex& have = real[quad].vertices[vertex];
                const Client::Render::SpriteVertex& want = recorded[quad].vertices[vertex];
                EXPECT_EQ(std::bit_cast<std::uint32_t>(have.x), std::bit_cast<std::uint32_t>(want.x)) << vertex;
                EXPECT_EQ(std::bit_cast<std::uint32_t>(have.y), std::bit_cast<std::uint32_t>(want.y)) << vertex;
                EXPECT_EQ(std::bit_cast<std::uint32_t>(have.u), std::bit_cast<std::uint32_t>(want.u)) << vertex;
                EXPECT_EQ(std::bit_cast<std::uint32_t>(have.v), std::bit_cast<std::uint32_t>(want.v)) << vertex;
                EXPECT_EQ(have.color, want.color) << vertex;
            }
        }
    }

    void ExpectTheFramesOfTheDialogs()
    {
        for (const std::string_view name :
             {"menu-row-1-hovered", "ok-70", "ok-70-hovered", "party-invitation-yes-hovered",
              "trade-request-no-hovered", "number-7d-typed-caret-on", "money-mark-1-typed", "chaos-mode-first-hovered",
              "jewel-menu-unmix-hovered", "jewel-choice-soul"})
            ExpectTheFrameDrawsWhatWasRecorded(name);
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

TEST_F(DialogFramesAt1024, ARealFrameHandsTheDialogsWhatTheHarnessDraws)
{
    ExpectTheFramesOfTheDialogs();
}

TEST_F(DialogFramesAt1920, ARealFrameHandsTheDialogsWhatTheHarnessDraws)
{
    ExpectTheFramesOfTheDialogs();
}
} // namespace
// The presses of each group (support/DialogPressScripts.cpp), recorded in data/dialogs/presses-*.txt with the dialogs
// as they were drawn by the ported code: every case's frames are the same as recorded and asserts the change it is
// named for.
class DialogPresses : public testing::TestWithParam<Client::Tests::PressGroup>
{
};

TEST_P(DialogPresses, TheDialogPressesReplay)
{
    const Client::Tests::PressGroup group = GetParam();
    const std::vector<std::string> played = Client::Tests::PlayTheGroup(group);
    const std::vector<std::string> differ = Client::Tests::CompareOrRecord(
        DialogData(Client::Tests::PressGroupFile(group)), played, Client::Tests::PressGroupHeader(group));
    for (const std::string& frame : differ)
        ADD_FAILURE() << frame;
}

INSTANTIATE_TEST_SUITE_P(Groups, DialogPresses,
                         testing::Values(Client::Tests::PressGroup::MenuAndNotices, Client::Tests::PressGroup::Boxes,
                                         Client::Tests::PressGroup::Questions, Client::Tests::PressGroup::Mix,
                                         Client::Tests::PressGroup::PanelsAndMove));
