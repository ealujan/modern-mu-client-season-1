#include "Render/ReferenceScreen.h"
#include "Render/Text/FontSet.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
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
#include "Ui/DialogView.h"
#include "Ui/GameHudContext.h"
#include "Ui/UiCanvas.h"
#include "Hud/Dialogs/GameDialogDrawing.h"
#include "Hud/Dialogs/GameDialogFill.h"
#include "Hud/ModuleStates.h"
#include "Session/SessionContexts.h"
#include "Session/RuntimeStates.h"
#include <glm/ext/vector_float2.hpp>
#include "Ui/GameDialogs.h"
#include "support/TemporaryFolder.h"
#include "support/DialogPressScripts.h"
#include "support/DialogDocuments.h"
#include "support/DialogPresses.h"
#include "support/BarArt.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/LinesInPieces.h"
#include "support/RecordingFrameTarget.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float3.hpp>
#include <cstdint>
#include <gtest/gtest.h>

#include <algorithm>
#include <iterator>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <span>
#include <fstream>
#include <functional>
#include <ios>
#include <limits>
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

constexpr std::string_view HandOffHeader =
    "dialogs Task 1 (lesson 17, R15): the batch around each case of quads.txt: \"in\", the batch when the piece "
    "starts\n"
    "drawing, and \"out\", the batch when it stops (the color's four channels as bits, blend 0 normal 1 additive 2\n"
    "opaque, alpha test, texture). The real frames of ARealFrameHandsThePieces... (1024 x 768 and 1920 x 1080) and\n"
    "EveryDialogsStateLeavesTheBatchAsRecorded compare each as a whole with the batch read at a seam of the frame:\n"
    "- dialogs (0x637696): \"in\" at the duel request's port, called right before the stage: what the window list\n"
    "  (0x637680) leaves, white and opaque. \"out\" at the options panel's flushSprites, the stage right after (the "
    "panel\n"
    "  open): nothing in between writes the batch;\n"
    "- panels' dialog (step 18 of the HUD's stage, 0x660830): \"in\" and \"out\" at its turn in 0x6579e0, before and\n"
    "  after it draws (PanelDialogSeam): white, opaque on the way in;\n"
    "- /move (the overlays, 0x6376bb): no seam at its entry. \"in\" is DERIVED from the stage right before, the "
    "messages\n"
    "  (0x6376a0), which always write Alpha and white (MessageArea.cpp:312-314) and draw nothing in a quiet frame;\n"
    "  the stage is not callable on its own (it is not exported), so a real frame with /move shut and the set label\n"
    "  on shows it: the label measures its first line before it writes anything (white, alpha, alpha test on). The\n"
    "  tooltips' opaque blend and the dialogs' tint before it do not reach /move. \"out\" is the same read with /move\n"
    "  open;\n"
    "- the dialog's item (0x6376dc): \"in\" is what the cursor (0x6376d7), the stage right before, leaves: the "
    "harness\n"
    "  runs Hud::DrawTheGameCursor and drops its quad; a real frame shows it at the item pass's flushSprites (the "
    "pass\n"
    "  starts with it). \"out\" is read at the flushModels that ends the pass, inside the item's own draw. A kind "
    "that\n"
    "  draws no item has no pass: its \"in\" and \"out\" are the same, and the cursor's quad goes out with them.";

constexpr std::string_view ItemsHeader =
    "dialogs Task 1: where the dialog's 3D item stands in each state of the item's piece, at both sizes: the origin "
    "of\n"
    "each triangle it drew (the float bits) and the rand() and the angles after it.";

// The art of a piece's quads: a text's and a flat quad's left out.
std::vector<Client::Tests::DrawnVertex> ArtOf(const std::vector<Client::Tests::DrawnVertex>& vertices)
{
    std::vector<Client::Tests::DrawnVertex> art;
    std::ranges::copy_if(vertices, std::back_inserter(art), [](const Client::Tests::DrawnVertex& vertex)
                         { return vertex.texture.find('\\') != std::string::npos; });
    return art;
}

// quads.txt: what the deleted ported drawing drew for a state on a screen; the documents draw it
// (test_season1_dialogs.cpp).
const std::vector<Client::Tests::DrawnVertex>& RecordedQuads(std::string_view name, Client::Core::PixelSize screen)
{
    static const std::vector<RecordedCase> Recorded = Client::Tests::ReadRecordedCases(DialogData("quads.txt"));
    const auto found = std::ranges::find_if(Recorded, [&](const RecordedCase& entry)
                                            { return entry.name == name && entry.screen == screen; });
    static const std::vector<Client::Tests::DrawnVertex> None;
    EXPECT_NE(found, Recorded.end()) << name << " was not recorded";
    return found == Recorded.end() ? None : found->vertices;
}

// An after line without the texts the piece drew: the documents write them, and test_dialog_views.cpp holds their
// bytes (TheViewsHoldTheRecordedTexts).
std::string WithoutTexts(std::string line)
{
    const std::size_t from = line.find(" | texts=");
    if (from == std::string::npos)
        return line;
    return line.erase(from, line.find(" | ", from + 3) - from);
}

// The texts column of an after line: empty for a piece that drew none.
std::string TextsOf(const std::string& line)
{
    const std::size_t from = line.find(" | texts=");
    return from == std::string::npos ? std::string() : line.substr(from, line.find(" | ", from + 3) - from);
}

// The box that a quad's vertices cover.
struct Extent
{
    glm::vec2 low{std::numeric_limits<float>::max()};
    glm::vec2 high{std::numeric_limits<float>::lowest()};

    void Take(glm::vec2 point)
    {
        low = glm::min(low, point);
        high = glm::max(high, point);
    }
};

constexpr std::size_t QuadVertices = 6;

// A quad drawn at another size and its recorded one moved there, in screen pixels from the top.
struct MovedQuad
{
    Extent drawn;
    Extent recorded;
    // The recorded one where it was recorded, at 1024 x 768: a text's width does not move with the canvas.
    Extent original;
    bool text = false;
};

// The recording's quads moved to `screen` by `target`, from the 1024 x 768 canvas `recordedOn`, beside what the
// documents drew: the texture, the color and the blend of each are the recorded ones, and the art's UVs too.
std::vector<MovedQuad> MoveTheQuads(const std::vector<Client::Tests::DrawnVertex>& drawn,
                                    const std::vector<Client::Tests::DrawnVertex>& recorded,
                                    Client::Core::PixelSize screen, const Client::Render::CanvasTransform& target,
                                    const Client::Render::CanvasTransform& recordedOn)
{
    const glm::vec2 origin = target.ToReference({0.0f, 0.0f});
    // Measured over many pixels: the difference of two neighbors keeps too few digits to place a quad to 0.01.
    constexpr float Span = 1024.0f;
    const glm::vec2 step = (target.ToReference({Span, Span}) - origin) / Span;
    const auto placeOf = [](const Client::Tests::DrawnVertex& vertex, int height)
    {
        return glm::vec2{std::bit_cast<float>(vertex.bits[0]),
                         static_cast<float>(height) - std::bit_cast<float>(vertex.bits[1])};
    };
    std::vector<MovedQuad> quads;
    for (std::size_t from = 0; from < drawn.size(); from += QuadVertices)
    {
        MovedQuad& quad = quads.emplace_back();
        quad.text = recorded[from].texture.starts_with("text ");
        for (std::size_t at = from; at < from + QuadVertices; ++at)
        {
            SCOPED_TRACE(std::format("vertex {} {}", at, recorded[at].texture));
            EXPECT_EQ(drawn[at].texture, recorded[at].texture);
            EXPECT_EQ(drawn[at].color, recorded[at].color);
            EXPECT_EQ(drawn[at].blend, recorded[at].blend);
            EXPECT_EQ(drawn[at].texture.starts_with("text "), quad.text);
            quad.drawn.Take(placeOf(drawn[at], screen.height));
            const glm::vec2 original = placeOf(recorded[at], 768);
            quad.original.Take(original);
            quad.recorded.Take((recordedOn.ToReference(original) - origin) / step);
            if (!quad.text)
            {
                EXPECT_EQ(drawn[at].bits[2], recorded[at].bits[2]);
                EXPECT_EQ(drawn[at].bits[3], recorded[at].bits[3]);
            }
        }
    }
    return quads;
}

// The art and the flat quads lie exactly where the recorded ones move to. What follows the letters, which keep their
// pixels while the canvas grows, does not: a text is as wide as it was recorded, and its left or center, and its top,
// are within 1.5 pixels of where it moves to (a centered text starts half a whole measured width before its middle).
// So are the left, the top and the bottom of the box under a typed text, whose right edge is the text's. A text wider
// than a letter box comes in tiles, side by side, and is placed as one line.
void ExpectTheSamePlaces(const std::vector<MovedQuad>& quads)
{
    constexpr float Exact = 0.01f;
    constexpr float Letters = 1.5f;
    const auto sameTop = [](const Extent& left, const Extent& right)
    { return std::abs(left.low.y - right.low.y) <= Exact; };
    for (std::size_t at = 0; at < quads.size(); ++at)
    {
        SCOPED_TRACE(std::format("quad {}", at));
        MovedQuad quad = quads[at];
        const bool underAText = !quad.text && at + 1 < quads.size() && quads[at + 1].text &&
                                sameTop(quad.recorded, quads[at + 1].recorded) &&
                                std::abs(quad.recorded.high.x - quads[at + 1].recorded.high.x) <= Exact;
        while (quad.text && at + 1 < quads.size() && quads[at + 1].text &&
               sameTop(quad.recorded, quads[at + 1].recorded) &&
               std::abs(quad.recorded.high.x - quads[at + 1].recorded.low.x) <= Exact)
        {
            ++at;
            quad.drawn.Take(quads[at].drawn.high);
            quad.recorded.Take(quads[at].recorded.high);
            quad.original.Take(quads[at].original.high);
        }
        const float left = std::abs(quad.drawn.low.x - quad.recorded.low.x);
        const float top = std::abs(quad.drawn.low.y - quad.recorded.low.y);
        if (quad.text)
        {
            const float center =
                std::abs(quad.drawn.low.x + quad.drawn.high.x - quad.recorded.low.x - quad.recorded.high.x) / 2.0f;
            EXPECT_LE(std::min(left, center), Letters) << "left " << left << ", center " << center;
            EXPECT_LE(top, Letters);
            EXPECT_NEAR(quad.drawn.high.x - quad.drawn.low.x, quad.original.high.x - quad.original.low.x, Exact);
            continue;
        }
        EXPECT_LE(left, underAText ? Letters : Exact);
        EXPECT_LE(top, underAText ? Letters : Exact);
        // The box under a typed text ends where its text does, and is as high as the field, not as the letters.
        EXPECT_NEAR(quad.drawn.high.x, underAText ? quads[at + 1].drawn.high.x : quad.recorded.high.x, Exact);
        EXPECT_NEAR(quad.drawn.high.y, quad.recorded.high.y, underAText ? Letters : Exact);
    }
}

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

    // What one state leaves on one screen: its after line and hand-off and, for the item's piece, its lines. The piece
    // draws no vertex of its own: its documents do.
    struct Played
    {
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
        EXPECT_TRUE(scene.sprites.Vertices().empty()) << state.name;
        played.handOff = Client::Tests::HandOffLineOf(state, screen, in, Client::Tests::HandOffOf(scene.sprites));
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

    // The piece of the state `name` drawn by the documents at `windows.screen`: every quad of its recording at 1024 x
    // 768, moved to the screen's `canvas`.
    void ExpectTheDocumentsFollowTheCanvas(Client::Tests::DialogDocuments& windows, std::string_view name,
                                           Client::Render::Canvas canvas,
                                           const Client::Render::CanvasTransform& recordedOn)
    {
        constexpr Client::Core::PixelSize Recorded{1024, 768};
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        ASSERT_NE(found, Client::Tests::DialogStates().end()) << name;
        DialogScene shown(m_data);
        shown.sprites.Begin(windows.screen);
        shown.Open(*found);
        windows.documents.list.ClearCommands();
        ASSERT_TRUE(windows.DrawThePiece(shown, found->piece).HasValue());
        const Client::Tests::BarArt art(m_dataRoot, Client::Tests::DialogArtSlots);
        const std::vector<Client::Tests::DrawnVertex> drawn =
            Client::Tests::GuiVertices(windows.documents.list, windows.documents.store, art);
        const std::vector<Client::Tests::DrawnVertex>& recorded = RecordedQuads(name, Recorded);
        ASSERT_FALSE(recorded.empty());
        ASSERT_EQ(drawn.size(), recorded.size());
        ExpectTheSamePlaces(MoveTheQuads(drawn, recorded, windows.screen,
                                         Client::Render::ScreenLayout::For(windows.screen).Transform(canvas),
                                         recordedOn));
    }
};

// The documents lie where the ported drawing did after a resize and at another interface size (dialogs Task 4): the
// dialogs on the HUD's canvas, /move on the left one.
TEST_F(DialogScenesTest, TheDialogsFollowTheInterfaceSize)
{
    constexpr Client::Core::PixelSize Xga{1024, 768};
    constexpr Client::Core::PixelSize Hd900{1600, 900};
    constexpr std::pair<std::string_view, Client::Render::Canvas> States[] = {
        {"menu-row-1-hovered", Client::Render::Canvas::Hud},
        {"ok-70-hovered", Client::Render::Canvas::Hud},
        {"party-invitation", Client::Render::Canvas::Hud},
        {"money-mark-1-typed", Client::Render::Canvas::Hud},
        {"move", Client::Render::Canvas::Left}};
    // Two sizes that the screen's fit caps alike would be one picture, drawn twice.
    constexpr std::array<int, 2> Percents{75, 100};
    for (const Client::Render::Canvas canvas : {Client::Render::Canvas::Hud, Client::Render::Canvas::Left})
        ASSERT_NE(Client::Render::ScreenLayout::For(Hd900, Percents[0]).Transform(canvas),
                  Client::Render::ScreenLayout::For(Hd900, Percents[1]).Transform(canvas));
    for (const int percent : Percents)
    {
        // The canvases the recording was made on, before any interface size.
        const auto recordedOn = Client::Render::ScreenLayout::For(Xga);
        const std::array<Client::Render::CanvasTransform, 2> canvases{
            recordedOn.Transform(Client::Render::Canvas::Hud), recordedOn.Transform(Client::Render::Canvas::Left)};
        const Client::Tests::ScopedInterfaceScale scale(percent);
        Client::Tests::DialogDocuments windows(Xga);
        ASSERT_TRUE(windows.Opened());
        windows.documents.host->Resize(Hd900);
        windows.screen = Hd900;
        for (const auto& [name, canvas] : States)
        {
            SCOPED_TRACE(std::format("{} at {} %", name, percent));
            ExpectTheDocumentsFollowTheCanvas(windows, name, canvas,
                                              canvases[canvas == Client::Render::Canvas::Left ? 1 : 0]);
        }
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
    const std::vector<std::string> recorded = Client::Tests::RecordedAfterLines(DialogData("after.txt"));
    const std::vector<Played> played = PlayEverything();
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t index = 0; index < played.size(); ++index)
        EXPECT_EQ(WithoutTexts(played[index].after), WithoutTexts(recorded[index]));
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

// The event boxes are opened by the 0x93 packet (R13): the OK button the packet writes is in the view and the results
// it copies are in the rows; 0xa9's and 0xaa's rows are in it too (their Text.bmd records are made, because the data's
// are empty).
TEST_F(DialogScenesTest, TheEventBoxesAndTheNoticeRowsAreInTheView)
{
    struct PlayedState
    {
        std::unique_ptr<DialogScene> scene;
        Client::Ui::DialogView view;
    };
    const auto played = [this](std::string_view name, PlayedState& result)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        ASSERT_NE(found, Client::Tests::DialogStates().end()) << name;
        result.scene = std::make_unique<DialogScene>(m_data);
        result.scene->sprites.Begin(Client::Core::PixelSize{1024, 768});
        result.scene->Open(*found);
        Client::Ui::DialogPorts ports;
        ports.show = [&result](const Client::Ui::DialogView& view) { result.view = view; };
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(*result.scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(result.scene->world);
        states.dialogs = &ports;
        EXPECT_TRUE(Client::Hud::Dialogs::DrawTheGameDialogs(context, states).HasValue()) << name;
    };
    const auto okButtons = [](const Client::Ui::DialogView& view)
    {
        return std::ranges::count_if(view.buttons, [](const Client::Ui::DialogButtonView& button)
                                     { return button.art == "aceptar"; });
    };
    PlayedState devil;
    ASSERT_NO_FATAL_FAILURE(played("event-8b-devil-square", devil));
    EXPECT_EQ(devil.scene->world.Dialogs().current, 0x8b);
    EXPECT_EQ(devil.scene->world.DialogBox().buttons[0].y, 0x104);
    EXPECT_GT(devil.scene->world.DialogBox().buttons[0].state, 0);
    EXPECT_EQ(okButtons(devil.view), 1);
    // The own record (the first) goes in the last row; the ranking's names are drawn.
    EXPECT_TRUE(std::ranges::any_of(devil.view.rows,
                                    [](const Client::Ui::DialogRowView& row)
                                    {
                                        return row.text.find("\xc3\x91"
                                                             "and\xc3\xba") != std::string::npos;
                                    }));
    PlayedState blood;
    ASSERT_NO_FATAL_FAILURE(played("event-97-blood-castle-won", blood));
    EXPECT_EQ(blood.scene->world.Dialogs().current, 0x97);
    EXPECT_EQ(blood.scene->world.DialogBox().buttons[0].y, 0x82);
    PlayedState chaosWon;
    ASSERT_NO_FATAL_FAILURE(played("event-9b-chaos-castle-won", chaosWon));
    EXPECT_EQ(chaosWon.scene->world.Dialogs().current, 0x9b);
    PlayedState chaosLost;
    ASSERT_NO_FATAL_FAILURE(played("event-9b-chaos-castle-lost", chaosLost));
    EXPECT_EQ(okButtons(chaosLost.view), 1);
    for (const std::string_view name : {"question-a9-kind-0", "question-aa"})
    {
        PlayedState notice;
        ASSERT_NO_FATAL_FAILURE(played(name, notice));
        EXPECT_TRUE(std::ranges::any_of(notice.view.rows,
                                        [](const Client::Ui::DialogRowView& row) { return !row.text.empty(); }))
            << name;
    }
}

// Lesson 13: two states that draw the same quads, start from and hand over the same batch and leave the same globals
// are the same state (the batch and the globals are played; the quads and the texts are the recording's, and what the
// documents draw is held by test_season1_dialogs.cpp), and the name that follows the first says so (`sameAs`). Each
// sameAs names a state that is identical at every size, and every identical group names its first.
TEST_F(DialogScenesTest, StatesThatAreByteIdenticalSayTheyAre)
{
    const auto withoutName = [](const std::string& line, const DialogState& state)
    { return line.substr(state.name.size() + 1); };
    std::map<std::string, std::vector<const DialogState*>> groups;
    // The recorded line of each case by "name piece WxH ", for the texts it drew.
    std::map<std::string, std::string> recorded;
    for (const std::string& line : Client::Tests::RecordedAfterLines(DialogData("after.txt")))
        recorded.emplace(line.substr(0, line.find(" rand=")), line);
    for (const DialogState& state : Client::Tests::DialogStates())
    {
        std::string key;
        for (const Client::Core::PixelSize screen : Client::Tests::DialogScreensOf(state))
        {
            const Played played = Play(state, screen);
            key += KeyOf(RecordedQuads(state.name, screen));
            const std::string start = played.after.substr(0, played.after.find(" rand="));
            ASSERT_TRUE(recorded.contains(start)) << start;
            key += withoutName(played.handOff, state) + withoutName(WithoutTexts(played.after), state) +
                   TextsOf(recorded.at(start));
            // The dialog's item is the item piece's drawing: its lines (items.txt) tell two states apart too.
            for (const std::string& line : played.items)
                key += line.starts_with("case ") ? line.substr(std::string_view("case ").size() + state.name.size())
                                                 : line;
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
    const auto caretOf = [this](std::string name)
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [&name](const DialogState& state) { return state.name == name; });
        EXPECT_NE(found, Client::Tests::DialogStates().end()) << name;
        DialogScene scene(m_data);
        scene.sprites.Begin(Client::Core::PixelSize{1024, 768});
        scene.Open(*found);
        Client::Ui::GameHudContext context = Client::Tests::DialogContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, Client::Render::Canvas::Hud);
        Client::Ui::DialogView view;
        const Client::Hud::ModuleStates states = Client::Session::HudModuleStatesOf(scene.world);
        EXPECT_TRUE(Client::Hud::Dialogs::FillTheOpenDialog(context, states, view).HasValue()) << name;
        EXPECT_TRUE(view.fieldShown) << name;
        return view.field.caretColumn;
    };
    for (const std::string_view pair : {"number-7d-typed-caret", "number-95-typed-caret", "money-typed-caret"})
    {
        EXPECT_GE(caretOf(std::format("{}-on", pair)), 0) << pair;
        EXPECT_EQ(caretOf(std::format("{}-off", pair)), -1) << pair;
    }
    EXPECT_NE(afterOf("paged-middle-left-pressed").find("click=0"), std::string::npos);
    EXPECT_NE(afterOf("paged-first-left-pressed-at-the-limit").find("click=1"), std::string::npos);
    EXPECT_NE(afterOf("paged-middle-left-hovered").find("click=0"), std::string::npos);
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
// batch the dialog starts from and the one it leaves, and gives the turn to the dialog that was there.
class PanelDialogSeam final : public Client::Ui::IPanelDialog
{
public:
    PanelDialogSeam(Client::Kernel::WorldState& world, std::function<void()> seen, std::function<void()> left)
        : m_world(world), m_inner(world.PanelTable().Dialog()), m_seen(std::move(seen)), m_left(std::move(left))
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
        auto drawn = m_inner->DrawTheDialog(context);
        m_left();
        return drawn;
    }

private:
    Client::Kernel::WorldState& m_world;
    Client::Ui::IPanelDialog* m_inner;
    std::function<void()> m_seen;
    std::function<void()> m_left;
};

// What a real frame hands the dialogs (lesson 3) and what it gets back (lesson 17): the documents' art of each piece,
// in the frame of a game scene as Main makes it, is the recording's, the batch the dialogs, the panels' dialog and
// /move start from is read at a seam of the frame, and the first quad of the piece that comes next is the one the
// harness draws after its piece.
class DialogFrames : public Client::Tests::GuiScene
{
public:
    explicit DialogFrames(Client::Core::PixelSize screen, bool optionsOpen = false)
        : GuiScene(screen), m_optionsOpen(optionsOpen)
    {
        // ExpectTheSameArtInTheDocuments reads them.
        m_keepTheArt = true;
    }

protected:
    // The options panel open for the whole test: its flushSprites is the seam right after the dialogs.
    void TheWorld() override
    {
        if (m_optionsOpen)
            m_world->GameUi().optionsRequested = true;
    }

    // The set label after /move needs ItemSetOption.bmd.
    Client::Scenes::GameChatTables ChatTables() override
    {
        return Client::Scenes::GameChatTables{.setOptions = &Client::Tests::SetLabelTables().options};
    }

    struct Opened
    {
        std::vector<Client::Tests::FrameEvent> events;
        // The GUI's draws of the last frame.
        std::vector<GuiPoint> gui;
        // The batch at the duel request's port (the dialogs' start) and at the panels' dialog's turn.
        Client::Tests::BatchHandOff in{};
        bool seen = false;
        Client::Tests::BatchHandOff panelIn{};
        bool panelSeen = false;
        // The batch the panels' dialog leaves, read as the dialog returns to its turn.
        Client::Tests::BatchHandOff panelOut{};
        bool panelLeft = false;
        // The batch at each end of the 2D (the options panel's, right after the dialogs, is one), in order.
        std::vector<Client::Tests::BatchHandOff> flushes;
        // The batch at each end of the models' pass (the dialog item's pass ends inside the item's own draw).
        std::vector<Client::Tests::BatchHandOff> modelFlushes;
        // The batch at each measure of a text that is a bare line end (the set label's first line, which the label
        // measures before it writes anything), in order.
        std::vector<Client::Tests::BatchHandOff> labelMeasures;
    };

    // The scene's windows shut and the next piece's triggers off (the skill tooltip's off value is -1), so that each
    // frame starts from the same world.
    void ShutTheWindows()
    {
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->DialogBox() = Client::Ui::DialogBoxState{};
        m_world->Panels().delegated.panelDialog = Client::Ui::PanelDialogState{};
        m_world->Panels().overlayMode = 0;
        m_world->GameUi().skillTooltip = -1;
        m_world->Crywolf().ui.message = -1;
        m_world->ItemSets().byte9305 = 0;
        m_world->States().events.eventObject.reset();
    }

    // One frame with `state` opened (none: the windows shut), the mouse where `mouse` is (the state's, when it opens
    // one), with the next piece's trigger on if `next`. The batch is read at the duel request's port, which every
    // frame calls once, right before the dialogs' stage, and at the panels' dialog's turn.
    Opened FrameOf(const Client::Tables::GameData& data, const DialogState* state,
                   std::optional<Client::Ui::Point> mouse, bool next, Client::Render::Canvas canvas,
                   Client::Ui::Point* mouseOut = nullptr, bool label = false)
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
        if (label)
            Client::Tests::PrepareTheNextPiece(*m_world, DialogPiece::Move);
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
        // Each seam keeps only the last frame's reads (a press plays more than one frame).
        std::size_t seamFrame = 0;
        const auto noted =
            [&](std::vector<Client::Tests::BatchHandOff>& reads, const Client::Render::SpriteBatch& batch)
        {
            if (seamFrame != m_target.frames.size())
            {
                seamFrame = m_target.frames.size();
                opened.flushes.clear();
                opened.modelFlushes.clear();
                opened.labelMeasures.clear();
            }
            reads.push_back(Client::Tests::HandOffOf(batch));
        };
        m_target.onFlush = [&](const Client::Render::SpriteBatch& batch) { noted(opened.flushes, batch); };
        m_target.onFlushModels = [&](const Client::Render::SpriteBatch& batch) { noted(opened.modelFlushes, batch); };
        m_target.TextDrawer().onMeasure = [&](std::string_view text)
        {
            if (text == "\n")
                noted(opened.labelMeasures, m_target.Sprites());
        };
        const PanelDialogSeam seam(
            *m_world,
            [&]
            {
                opened.panelIn = Client::Tests::HandOffOf(m_target.Sprites());
                opened.panelSeen = true;
            },
            [&]
            {
                opened.panelOut = Client::Tests::HandOffOf(m_target.Sprites());
                opened.panelLeft = true;
            });
        static_cast<void>(Play(Client::Tests::ScenePress{
            .gesture = Client::Tests::Gesture::Hover,
            .canvas = canvas,
            .reference = {static_cast<float>(setup.mouse.x), static_cast<float>(setup.mouse.y)},
            .note = state != nullptr ? state->name : std::string("baseline")}));
        ports.show = before;
        m_target.onFlush = nullptr;
        m_target.onFlushModels = nullptr;
        m_target.TextDrawer().onMeasure = nullptr;
        if (seamFrame != m_target.frames.size())
        {
            opened.flushes.clear();
            opened.modelFlushes.clear();
            opened.labelMeasures.clear();
        }
        opened.events = m_target.frames.back().events;
        std::ranges::copy_if(m_guiPoints, std::back_inserter(opened.gui),
                             [this](const GuiPoint& point) { return point.frame == m_target.frames.size() - 1; });
        return opened;
    }

    // A document's piece in the real frame: the GUI's draws the frame without the dialog lacks hold, in order, the art
    // vertices of the ported quads.
    static void ExpectTheSameArtInTheDocuments(const Opened& with, const Opened& without,
                                               const std::vector<Client::Tests::DrawnVertex>& recorded)
    {
        std::vector<Client::Tests::DrawnVertex> drawn;
        for (const GuiPoint& point : with.gui)
        {
            const bool alsoWithout = std::ranges::any_of(without.gui, [&point](const GuiPoint& other)
                                                         { return other.vertexHash == point.vertexHash; });
            if (!alsoWithout)
                drawn.insert(drawn.end(), point.art.begin(), point.art.end());
        }
        // /move has no art of its own: none may appear.
        Client::Tests::ExpectTheSameVertices(drawn, recorded);
    }

    // The batch `state`'s piece starts from and leaves, in the real frame, read at the seams that come before the next
    // stage writes it (lesson 17, R15), against the harness's. The whole batch is compared: the color's four channels,
    // the blend, the alpha test and the texture switch.
    // - The dialogs' "in" is read at the duel request's port, called right before their stage; their "out" has its seam
    //   only where the options panel is open (DialogFramesWithTheOptions): its flushSprites comes right after them.
    // - The panels' dialog's "in" and "out" are read at its turn in 0x6579e0, before and after the dialog draws.
    // - /move's "in" is what the messages (the stage before) left: read at the set label's first measure with /move
    // shut
    //   (the label measures before it writes anything), and its "out" at the same measure with /move open.
    // - The dialog item's "in" is the flushSprites its 3D pass starts with, and its "out" the flushModels that ends it.
    struct HarnessBatch
    {
        Client::Tests::BatchHandOff in;
        Client::Tests::BatchHandOff out;
        // The item piece: whether it drew a 3D item (some kinds of the warnings draw none).
        bool itemDrawn = false;
    };

    void ExpectTheBatchAround(const DialogState& state, const HarnessBatch& harness, const Opened& with,
                              const Client::Tables::GameData& data, Client::Ui::Point mouse,
                              Client::Render::Canvas canvas)
    {
        const Client::Tests::BatchHandOff& in = harness.in;
        const Client::Tests::BatchHandOff& out = harness.out;
        switch (state.piece)
        {
        case DialogPiece::Dialogs:
            EXPECT_TRUE(with.seen);
            EXPECT_EQ(with.in, in);
            break;
        case DialogPiece::PanelDialog:
            EXPECT_TRUE(with.panelSeen);
            EXPECT_EQ(with.panelIn, in);
            EXPECT_TRUE(with.panelLeft);
            EXPECT_EQ(with.panelOut, out);
            break;
        case DialogPiece::Move:
        {
            EXPECT_TRUE(with.labelMeasures.empty()) << "the label is off in this frame";
            const Opened shut = FrameOf(data, nullptr, mouse, false, canvas, nullptr, true);
            ASSERT_FALSE(shut.labelMeasures.empty());
            EXPECT_EQ(shut.labelMeasures.front(), in);
            const Opened onward = FrameOf(data, &state, mouse, true, canvas);
            ASSERT_FALSE(onward.labelMeasures.empty());
            EXPECT_EQ(onward.labelMeasures.front(), out);
            break;
        }
        case DialogPiece::Item:
        {
            if (!harness.itemDrawn)
            {
                // No pass: nothing is drawn, so the batch stays as the cursor left it, and the cursor's quad (the
                // frame's last) went out with it.
                EXPECT_EQ(in, out);
                const Client::Tests::FrameEvent& cursor = with.events.back();
                ASSERT_EQ(cursor.kind, Client::Tests::FrameEvent::Kind::Quad);
                EXPECT_EQ(cursor.blend, in.blend);
                EXPECT_EQ(cursor.alphaTest, in.alphaTest);
                EXPECT_EQ(cursor.vertices[0].color, in.color);
                break;
            }
            // The frame's last events: the cursor's quad, the pass's flushSprites and flushModels, the cursor's quad.
            ASSERT_GE(with.events.size(), 4u);
            const auto last = with.events.size();
            EXPECT_EQ(with.events[last - 3].kind, Client::Tests::FrameEvent::Kind::Flush);
            EXPECT_EQ(with.events[last - 2].kind, Client::Tests::FrameEvent::Kind::Models);
            ASSERT_FALSE(with.flushes.empty());
            ASSERT_FALSE(with.modelFlushes.empty());
            EXPECT_EQ(with.flushes.back(), in);
            EXPECT_EQ(with.modelFlushes.back(), out);
            break;
        }
        }
    }

    // /move is followed by the set label (the scene is given the table), turned on in a second frame: its box is its
    // document's, so that frame has one more GUI draw and no quad of its own. The batch it starts from is checked with
    // the label's measures (ExpectTheBatchAround).
    void ExpectTheSetLabelsDocumentAfter(const Client::Tables::GameData& data, const DialogState& state,
                                         const Opened& with, Client::Ui::Point mouse, Client::Render::Canvas canvas)
    {
        const Opened onward = FrameOf(data, &state, mouse, true, canvas);
        const std::vector<Client::Tests::FrameEvent> nextEvents = EventsBetween(onward.events, with.events);
        const auto count = [&nextEvents](Client::Tests::FrameEvent::Kind kind)
        { return std::ranges::count(nextEvents, kind, &Client::Tests::FrameEvent::kind); };
        EXPECT_EQ(count(Client::Tests::FrameEvent::Kind::Quad), 0);
        EXPECT_GE(count(Client::Tests::FrameEvent::Kind::GuiFlush), 1);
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
        DialogItemsRig rig;
        ASSERT_TRUE(Client::Tests::DrawTheDialogPiece(harness, *found, &rig).HasValue());
        const Client::Tests::BatchHandOff harnessOut = Client::Tests::HandOffOf(harness.sprites);
        // The documents' art, as GuiScene keeps it: the textures named "art".
        std::vector<Client::Tests::DrawnVertex> artVertices = ArtOf(RecordedQuads(name, Screen()));
        for (Client::Tests::DrawnVertex& vertex : artVertices)
            vertex.texture.clear();
        static_cast<void>(Client::Tests::DialogAfterLine(harness, *found, Screen(), {}));
        const Client::Tests::DialogNextQuad harnessNext = Client::Tests::DialogNextQuadOf(harness, *found);

        Client::Ui::Point mouse;
        // The mouse is in the units of the canvas the piece is drawn on: /move is on the left edge.
        const Client::Render::Canvas canvas =
            found->piece == DialogPiece::Move ? Client::Render::Canvas::Left : Client::Render::Canvas::Hud;
        const Opened with = FrameOf(data, &*found, std::nullopt, false, canvas, &mouse);
        const Opened without = FrameOf(data, nullptr, mouse, false, canvas);
        // The item is 3D and draws no art of its own (the real frame's art is its dialog's, the dialogs' piece).
        if (found->piece != DialogPiece::Item)
        {
            // Both sides empty would compare equal: only /move has no art.
            if (found->piece != DialogPiece::Move)
            {
                ASSERT_FALSE(artVertices.empty()) << "nothing was recorded";
            }
            ExpectTheSameArtInTheDocuments(with, without, artVertices);
        }
        const auto dialogArt = [](const Client::Tests::FrameEvent& event)
        {
            return event.kind == Client::Tests::FrameEvent::Kind::Quad && event.texture.has_value() &&
                   std::ranges::find(Client::Tests::DialogArtSlots, event.texture->value) !=
                       Client::Tests::DialogArtSlots.end();
        };
        EXPECT_EQ(std::ranges::count_if(EventsBetween(with.events, without.events), dialogArt), 0)
            << "a dialog's art is drawn beside its document";

        ExpectTheBatchAround(*found, {harnessIn, harnessOut, !rig.TriangleOrigins().empty()}, with, data, mouse,
                             canvas);
        if (found->piece == DialogPiece::Item)
            return;
        if (found->piece == DialogPiece::Move)
        {
            ExpectTheSetLabelsDocumentAfter(data, *found, with, mouse, canvas);
            return;
        }

        // What the next piece gets. The panels' dialog is followed by the Crywolf notice, turned on in a second frame:
        // its first quad is the one that frame has and the first does not. The dialogs are followed by the tooltips,
        // which only a hover of the bar's skills turns on, so their batch is read where the frame always draws after
        // them, with the stages between drawing nothing: the cursor, the last quad of the frame.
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

    // The batch the dialogs leave: the harness's, and the real frame's at the options panel's flushSprites, the stage
    // right after the dialogs (the one before the frame's last GuiFlush, which is the panel's). Needs the panel open.
    void ExpectTheDialogsLeaveTheBatch(const DialogState& state)
    {
        SCOPED_TRACE(state.name);
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        const Client::Tables::GameData data = std::move(loaded).Value();
        DialogScene harness(data);
        harness.sprites.Begin(Screen());
        harness.Open(state);
        ASSERT_TRUE(Client::Tests::DrawTheDialogPiece(harness, state).HasValue());
        const Client::Tests::BatchHandOff out = Client::Tests::HandOffOf(harness.sprites);

        const Opened with = FrameOf(data, &state, std::nullopt, false, Client::Render::Canvas::Hud);
        ASSERT_TRUE(DocumentOpen("opciones"));
        const auto panel =
            std::ranges::find_if(with.events.rbegin(), with.events.rend(), [](const Client::Tests::FrameEvent& event)
                                 { return event.kind == Client::Tests::FrameEvent::Kind::GuiFlush; });
        ASSERT_NE(panel, with.events.rend());
        const auto guiAt = static_cast<std::size_t>(with.events.rend() - panel) - 1;
        ASSERT_GE(guiAt, 1u);
        ASSERT_EQ(with.events[guiAt - 1].kind, Client::Tests::FrameEvent::Kind::Flush);
        const auto flushesBefore = static_cast<std::size_t>(
            std::ranges::count_if(with.events.begin(), with.events.begin() + static_cast<std::ptrdiff_t>(guiAt - 1),
                                  [](const Client::Tests::FrameEvent& event)
                                  { return event.kind == Client::Tests::FrameEvent::Kind::Flush; }));
        ASSERT_LT(flushesBefore, with.flushes.size());
        EXPECT_EQ(with.flushes[flushesBefore], out);
    }

    void ExpectTheDialogsLeaveTheBatchOfEveryState()
    {
        std::size_t checked = 0;
        for (const DialogState& state : Client::Tests::DialogStates())
        {
            // The two states that stop in the original's draw (the cape of another layer) stop the real frame too.
            const auto screens = Client::Tests::DialogScreensOf(state);
            if (state.piece != DialogPiece::Dialogs || state.name.starts_with("mix-title-0x98-kind-28-cape-") ||
                std::ranges::find(screens, Screen()) == screens.end())
                continue;
            ExpectTheDialogsLeaveTheBatch(state);
            ++checked;
        }
        EXPECT_GT(checked, 200u);
    }

    void ExpectTheFramesOfThePieces()
    {
        for (const std::string_view name : {"menu-row-1-hovered",
                                            "ok-70",
                                            "ok-70-hovered",
                                            "party-invitation-yes-hovered",
                                            "trade-request-no-hovered",
                                            "number-7d-typed-caret-on",
                                            "money-mark-1-typed",
                                            "chaos-mode-first-hovered",
                                            "jewel-menu-unmix-hovered",
                                            "jewel-choice-soul",
                                            "jewel-unmix-soul-3-bundles-chosen",
                                            "event-8b-devil-square-ok-hovered",
                                            "event-97-blood-castle-won",
                                            "question-a9-kind-0",
                                            "question-aa",
                                            "warning-94-kind-0-yes-hovered",
                                            "message-2-rows-ok-hovered",
                                            "paged-middle-left-hovered",
                                            "answers-3-second-hovered",
                                            "panels-ok-hovered",
                                            "panels-yes-no",
                                            "move",
                                            "move-allowed-hovered",
                                            "item-94-kind-1",
                                            "item-98-kind-5"})
            ExpectTheRealFrameDrawsWhatWasRecorded(name);
    }

private:
    bool m_optionsOpen;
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

class DialogFramesWithTheOptionsAt1024 : public DialogFrames
{
public:
    DialogFramesWithTheOptionsAt1024() : DialogFrames(Client::Core::PixelSize{1024, 768}, true) {}
};

class DialogFramesWithTheOptionsAt1920 : public DialogFrames
{
public:
    DialogFramesWithTheOptionsAt1920() : DialogFrames(Client::Core::PixelSize{1920, 1080}, true) {}
};

TEST_F(DialogFramesAt1024, ARealFrameHandsThePiecesWhatTheHarnessDrawsAndGetsWhatItLeaves)
{
    ExpectTheFramesOfThePieces();
}

TEST_F(DialogFramesAt1920, ARealFrameHandsThePiecesWhatTheHarnessDrawsAndGetsWhatItLeaves)
{
    ExpectTheFramesOfThePieces();
}

// The dialogs' "out" in a real frame (lesson 17, R15): with the options panel open, its flushSprites comes right after
// the dialogs' stage, so every dialogs state (but the two that stop) leaves the batch handoff.txt records, as a whole.
TEST_F(DialogFramesWithTheOptionsAt1024, EveryDialogsStateLeavesTheBatchAsRecorded)
{
    ExpectTheDialogsLeaveTheBatchOfEveryState();
}

TEST_F(DialogFramesWithTheOptionsAt1920, EveryDialogsStateLeavesTheBatchAsRecorded)
{
    ExpectTheDialogsLeaveTheBatchOfEveryState();
}

// The two pieces without a seam at their entry start from what the stage before them leaves (R15): the messages for
// /move and the cursor for the dialog's item both write Alpha and white. A real frame shows each (the set label's first
// measure with /move shut, the cursor's own quad), and the harness starts both pieces from it.
TEST_F(DialogFramesAt1024, TheMessagesAndTheCursorLeaveTheBatchWhiteAndAlpha)
{
    constexpr Client::Tests::BatchHandOff WhiteAndAlpha{.color = Client::Render::Color{},
                                                        .blend = Client::Render::BlendMode::Alpha,
                                                        .alphaTest = true,
                                                        .texture = true};
    auto loaded = Client::Tables::LoadGameData(m_dataRoot);
    ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
    const Client::Tables::GameData data = std::move(loaded).Value();

    // The messages: the label (on, /move shut) measures its first line before it writes anything.
    const Opened shut = FrameOf(data, nullptr, std::nullopt, false, Client::Render::Canvas::Left, nullptr, true);
    ASSERT_FALSE(shut.labelMeasures.empty());
    EXPECT_EQ(shut.labelMeasures.front(), WhiteAndAlpha);
    // The cursor: its quad, the frame's last, went out with white and alpha, and the harness runs the same stage.
    const Opened quiet = FrameOf(data, nullptr, std::nullopt, false, Client::Render::Canvas::Hud);
    const Client::Tests::FrameEvent& cursor = quiet.events.back();
    ASSERT_EQ(cursor.kind, Client::Tests::FrameEvent::Kind::Quad);
    EXPECT_EQ(cursor.blend, WhiteAndAlpha.blend);
    EXPECT_EQ(cursor.alphaTest, WhiteAndAlpha.alphaTest);
    EXPECT_EQ(cursor.vertices[0].color, WhiteAndAlpha.color);
    for (const std::string_view name : {"move", "item-94-kind-1"})
    {
        const auto found = std::ranges::find_if(Client::Tests::DialogStates(),
                                                [name](const DialogState& state) { return state.name == name; });
        ASSERT_NE(found, Client::Tests::DialogStates().end()) << name;
        DialogScene harness(data);
        harness.sprites.Begin(Screen());
        harness.Open(*found);
        EXPECT_EQ(Client::Tests::HandOffOf(harness.sprites), WhiteAndAlpha) << name;
    }
}
} // namespace
// A group's presses at one of its sizes.
struct PressRun
{
    Client::Tests::PressGroup group;
    std::size_t screen = 0; // in PressScreens
};

// The part of a group's recording at one size: its "screen" line and the cases up to the next one.
std::vector<std::string> RecordedAtTheSize(const std::filesystem::path& path, const Client::Core::PixelSize& screen)
{
    std::ifstream file(path, std::ios::binary);
    EXPECT_TRUE(file.good()) << path.generic_string();
    const std::string wanted = std::format("screen {}x{}", screen.width, screen.height);
    std::vector<std::string> lines;
    bool inside = false;
    for (std::string line; std::getline(file, line);)
    {
        if (line.ends_with('\r'))
            line.pop_back();
        if (line.starts_with("screen "))
            inside = line == wanted;
        if (inside)
            lines.push_back(line);
    }
    return lines;
}

// The presses of each group (support/DialogPressScripts.cpp), recorded in data/dialogs/presses-*.txt with the dialogs
// as they were drawn by the ported code: every case's frames are the same as recorded and asserts the change it is
// named for. One run for each size, for its time; a recording takes both at once, in the first.
class DialogPresses : public testing::TestWithParam<PressRun>
{
};

TEST_P(DialogPresses, TheDialogPressesReplay)
{
    const auto [group, screen] = GetParam();
    const std::filesystem::path file = DialogData(Client::Tests::PressGroupFile(group));
    const std::span<const Client::Core::PixelSize> screens(Client::Tests::PressScreens);
    if (Client::Tests::RecordingGuiData())
    {
        if (screen != 0)
            GTEST_SKIP() << "recorded with the first size";
        static_cast<void>(Client::Tests::CompareOrRecord(file, Client::Tests::PlayTheGroup(group, screens),
                                                         Client::Tests::PressGroupHeader(group)));
        return;
    }
    const std::vector<std::string> played = Client::Tests::PlayTheGroup(group, screens.subspan(screen, 1));
    const Client::Tests::TemporaryFolder folder("dialog-presses-size");
    const std::filesystem::path part = folder.Path() / file.filename();
    {
        std::ofstream out(part, std::ios::binary);
        for (const std::string& line : RecordedAtTheSize(file, screens[screen]))
            out << line << '\n';
    }
    for (const std::string& frame : Client::Tests::CompareOrRecord(part, Client::Tests::JoinedAsRecorded(part, played),
                                                                   Client::Tests::PressGroupHeader(group)))
        ADD_FAILURE() << frame;
}

std::vector<PressRun> PressRuns()
{
    std::vector<PressRun> runs;
    for (const auto group : {Client::Tests::PressGroup::MenuAndNotices, Client::Tests::PressGroup::Boxes,
                             Client::Tests::PressGroup::Questions, Client::Tests::PressGroup::Mix,
                             Client::Tests::PressGroup::PanelsAndMove})
    {
        for (std::size_t screen = 0; screen < Client::Tests::PressScreens.size(); ++screen)
            runs.push_back({.group = group, .screen = screen});
    }
    return runs;
}

// The buttons the skin `movida` moves (tests/gui/data/skins/movida: 0x8a's OK and 0x91's OK 20 units right, the paged
// box's right arrow and the warnings' yes 10 lower) take their press with them: the same packets and changes as
// presses-cajas.txt and presses-preguntas.txt, at the new place, and nothing at what only the original covered.
std::vector<Client::Tests::PressCase> MovedBoxButtonCases(Client::Core::PixelSize screen)
{
    using Client::Tests::BoxOfSize;
    using Client::Tests::ClickAt;
    using Client::Tests::OpenState;
    using Client::Tests::PressCase;
    using Client::Tests::Reach;
    const auto at = [screen](int x, int y)
    { return ClickAt(Client::Tests::MiddlePixelOf(BoxOfSize(x, y, 1, 1), screen)); };
    // A point of the warning's yes, `below` units under its top.
    const auto yes = [](bool under) -> Client::Tests::BoxOfTheScene
    {
        return [under](Client::Tests::DialogPressScene& scene)
        {
            const Client::Ui::DialogButton& button = scene.World().DialogBox().buttons[0];
            return BoxOfSize(button.x + 0xd5 + 5, button.y + 0x64 + (under ? button.height + 5 : 3), 1, 1);
        };
    };
    const Reach nothing{.nothing = true};
    return {
        {.name = "moved ok 8a",
         .open = OpenState("message-2-rows"),
         .press = at(370, 210),
         .reach = {.open = 0, .sound = true}},
        {.name = "old ok 8a", .open = OpenState("message-2-rows"), .press = at(290, 210), .reach = nothing},
        {.name = "moved arrow 8c",
         .open = OpenState("paged-middle"),
         .press = at(384, 228),
         .reach = {.open = 0x8c, .line = "page=2/3"}},
        {.name = "old arrow 8c",
         .open = OpenState("paged-middle"),
         .press = at(384, 205),
         .reach = {.open = 0x8c, .line = "page=1/3"}},
        {.name = "moved yes 94",
         .open = OpenState("warning-94-kind-1"),
         .press = {},
         .reach = {.open = 0, .sent = {"c1043300"}, .sound = true},
         .aim = yes(true),
         .side = "middle"},
        {.name = "old yes 94",
         .open = OpenState("warning-94-kind-1"),
         .press = {},
         .reach = nothing,
         .aim = yes(false),
         .side = "middle"},
        {.name = "moved ok 91", .open = OpenState("shop-title-empty"), .press = at(320, 168), .reach = {.open = 0}},
        {.name = "old ok 91",
         .open = OpenState("shop-title-empty"),
         .press = at(260, 168),
         .reach = {.open = 0x91, .noPacket = true}},
    };
}

TEST(DialogSkinPresses, AMovedBoxButtonMovesItsClick)
{
    for (const Client::Core::PixelSize screen :
         {Client::Core::PixelSize{1024, 768}, Client::Core::PixelSize{1920, 1080}})
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        Client::Tests::DialogPressScene scene(screen, "movida");
        scene.Begin();
        ASSERT_FALSE(testing::Test::HasFatalFailure());
        for (const Client::Tests::PressCase& pressCase : MovedBoxButtonCases(screen))
        {
            SCOPED_TRACE(pressCase.name);
            static_cast<void>(scene.PlayTheCase(pressCase));
        }
        scene.End();
    }
}

// The skin `movida`'s second jewel stands 20 units to the right: it lights and is chosen there, and not where only the
// original lay.
TEST(DialogSkinPresses, AMovedJewelMovesItsClick)
{
    using Client::Tests::BoxOfSize;
    using Client::Tests::ClickAt;
    using Client::Tests::OpenState;
    for (const Client::Core::PixelSize screen :
         {Client::Core::PixelSize{1024, 768}, Client::Core::PixelSize{1920, 1080}})
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        const auto at = [screen](int x)
        { return ClickAt(Client::Tests::MiddlePixelOf(BoxOfSize(x, 195, 1, 1), screen)); };
        Client::Tests::DialogPressScene scene(screen, "movida");
        scene.Begin();
        ASSERT_FALSE(testing::Test::HasFatalFailure());
        static_cast<void>(scene.PlayTheCase({.name = "old soul",
                                             .open = OpenState("jewel-choice-none"),
                                             .press = at(335),
                                             .reach = {.open = 0xa2, .line = "jewel=0/255/255/"}}));
        static_cast<void>(scene.PlayTheCase({.name = "moved soul",
                                             .open = OpenState("jewel-choice-none"),
                                             .press = at(420),
                                             .reach = {.open = 0xa2, .line = "jewel=0/1/255/"}}));
        scene.End();
    }
}

// The skin `movida`'s first button of the panels' dialog (the Yes, the Confirm) stands 20 units to the right: it
// answers there, with the same reason and chat-room bytes, and not where only the original lay.
std::vector<Client::Tests::PressCase> MovedPanelsButtonCases()
{
    using Client::Tests::BoxOfSize;
    using Client::Tests::Opener;
    using Client::Tests::OpenState;
    using Client::Tests::PressCase;
    using Client::Tests::Reach;
    const auto open = [](std::string state) -> Opener
    {
        return [state = std::move(state)](Client::Tests::DialogPressScene& scene)
        {
            scene.WatchTheChatRooms();
            scene.OpenTheState(state);
        };
    };
    // A point of the button's row, at x.
    const auto at = [](std::size_t button, int x) -> Client::Tests::BoxOfTheScene
    {
        return [button, x](Client::Tests::DialogPressScene& scene)
        {
            const auto& base = scene.World().Panels().delegated.panelDialog.buttons[button].base;
            return BoxOfSize(x, base.y + 9, 1, 1);
        };
    };
    const Reach nothing{.nothing = true};
    const Reach yes{.open = 0, .noPacket = true, .line = "panel=0x0/"};
    const Reach confirmed{.open = 0, .sent = {"c108e60000010000"}, .line = "panel=0x0/"};
    const auto press = [&open, &at](std::string name, std::string state, std::size_t button, int x, Reach reach)
    {
        return PressCase{.name = std::move(name),
                         .open = open(std::move(state)),
                         .press = {},
                         .reach = std::move(reach),
                         .aim = at(button, x),
                         .side = "middle"};
    };
    return {press("old yes", "panels-yes-no", Client::Ui::PanelOkButton, 265, nothing),
            press("moved yes", "panels-yes-no", Client::Ui::PanelOkButton, 315, yes),
            press("old confirm", "panels-confirm-cancel", Client::Ui::PanelConfirmButton, 265, nothing),
            press("moved confirm", "panels-confirm-cancel", Client::Ui::PanelConfirmButton, 315, confirmed)};
}

// The skin `movida`'s rows of /move stand 10 units lower: the first destination, the allowed one, says the command
// where its row lies now, and not above it, where only the original lay.
std::vector<Client::Tests::PressCase> MovedMoveRowCases(Client::Core::PixelSize screen)
{
    using Client::Tests::OpenState;
    using Client::Tests::PressCase;
    using Client::Tests::Reach;
    // `below` units under the original first row's top, on the Left canvas, whose mouse the window reads.
    const auto at = [screen](int below) -> Client::Tests::BoxOfTheScene
    {
        return [screen, below](Client::Tests::DialogPressScene&)
        {
            const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(screen);
            const auto step = static_cast<std::uint32_t>(Client::Render::Text::FontStepFor(layout));
            const int row = static_cast<int>(Client::Render::ReferenceFromPixelsX(
                                step, layout.CanvasArea(Client::Render::Canvas::Left))) +
                            2;
            Client::Tests::Box box = Client::Tests::BoxOfSize(20, row + 0x1a + below, 1, 1);
            box.canvas = Client::Render::Canvas::Left;
            return box;
        };
    };
    const auto press = [&at](std::string name, int below, Reach reach)
    {
        return PressCase{.name = std::move(name),
                         .open = OpenState("move"),
                         .press = {},
                         .reach = std::move(reach),
                         .aim = at(below),
                         .side = "middle"};
    };
    return {press("old row", 4, Reach{.noPacket = true, .line = "overlay=4"}),
            press("moved row", 14, Reach{.sent = {"43616d706f"}, .line = "overlay=0"})};
}

// The last line of each case: the chat rooms' bytes, in a case that watches them.
std::vector<std::string> PlayOnTheMovedSkin(Client::Core::PixelSize screen,
                                            const std::vector<Client::Tests::PressCase>& cases)
{
    std::vector<std::string> lastLines;
    SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
    Client::Tests::DialogPressScene scene(screen, "movida");
    scene.Begin();
    if (testing::Test::HasFatalFailure())
        return lastLines;
    for (const Client::Tests::PressCase& pressCase : cases)
    {
        SCOPED_TRACE(pressCase.name);
        lastLines.push_back(scene.PlayTheCase(pressCase).back());
    }
    scene.End();
    return lastLines;
}

TEST(DialogSkinPresses, AMovedPanelsButtonMovesItsClick)
{
    for (const Client::Core::PixelSize screen : Client::Tests::PressScreens)
    {
        const std::vector<Client::Tests::PressCase> cases = MovedPanelsButtonCases();
        // Nothing for the chat rooms.
        EXPECT_EQ(PlayOnTheMovedSkin(screen, cases), std::vector<std::string>(cases.size(), "rooms -"));
    }
}

TEST(DialogSkinPresses, AMovedMoveRowMovesItsClick)
{
    for (const Client::Core::PixelSize screen : Client::Tests::PressScreens)
        static_cast<void>(PlayOnTheMovedSkin(screen, MovedMoveRowCases(screen)));
}

// The game scene opens the panels' dialog's and the /move window's documents and draws each on its canvas: the box's
// first piece at x 214 of the Hud, the window's background at x 1 of the Left canvas.
TEST(DialogSkinPresses, TheGameDrawsThePanelsDialogAndMoveWithTheirDocuments)
{
    constexpr Client::Core::PixelSize Screen{1920, 1080};
    const Client::Render::ScreenLayout layout = Client::Render::ScreenLayout::For(Screen);
    Client::Tests::DialogPressScene scene(Screen);
    scene.Begin();
    ASSERT_FALSE(testing::Test::HasFatalFailure());
    for (const auto& [state, x] : {std::pair{"panels-ok", layout.Transform(Client::Render::Canvas::Hud).X(214.0f)},
                                   std::pair{"move", layout.Transform(Client::Render::Canvas::Left).X(1.0f)}})
    {
        SCOPED_TRACE(state);
        scene.ResetTheWorld();
        scene.OpenTheState(state);
        static_cast<void>(scene.Frame(state));
        const std::vector<float> starts = scene.GuiStartsOfTheLastFrame();
        EXPECT_EQ(std::ranges::count(starts, x), 1);
    }
    scene.End();
}

INSTANTIATE_TEST_SUITE_P(Groups, DialogPresses, testing::ValuesIn(PressRuns()));
