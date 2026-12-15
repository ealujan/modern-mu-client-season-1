#include "Core/PixelSize.h"
#include "Hud/GameCommandsWindow.h"
#include "Party/GamePartyWindow.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/TextureSlot.h"
#include "Social/GameSocialDrawing.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/InventoryScenes.h"
#include "support/PartyScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The party's, the commands' and the duel's views (social Task 2): what the HUD fills and shows the documents, and the
// drawing they make of it, which must equal the drawing recorded before the split (data/party/quads.txt and
// handoff.txt).
namespace
{
using Client::Tests::PartyPiece;
using Client::Tests::PartyScene;
using Client::Tests::PartyState;
using Client::Tests::RecordedCase;

std::filesystem::path PartyData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "party" / name;
}

constexpr std::string_view QuadsHeader =
    "social Task 2, Step 1: the quads of each state of support/PartyScenes.h (the party's window, its closed list, "
    "its\n"
    "life bars, the commands, the duel's score and request) at 1024 x 768 and 1920 x 1080 on the canvas of its stage\n"
    "(Right, and Hud for the request and the score), as the ported drawing of 1a5b02bc made them, with the batch's\n"
    "hand-off after each.";

constexpr std::string_view HandOffHeader =
    "social Task 2, Step 1: the batch's state after each case of quads.txt, as the ported drawing left it.";

constexpr std::string_view AfterHeader =
    "social Task 2, Step 1: per state and size, what the ported drawing of 1a5b02bc left besides its quads: the "
    "rand()\n"
    "state after it (the world's width and the own record's accesses), the DC's text colors and font (hud.textColors,\n"
    "hud.dcFont), the last text measure (0x77f31b8, 0x77f31bc) and the corners (partyX, partyY, commandsX, commandsY).";

std::string_view PieceName(PartyPiece piece)
{
    switch (piece)
    {
    case PartyPiece::Window:
        return "window";
    case PartyPiece::List:
        return "list";
    case PartyPiece::Life:
        return "life";
    case PartyPiece::Commands:
        return "commands";
    case PartyPiece::Score:
        return "score";
    case PartyPiece::Request:
        return "request";
    }
    return "?";
}

Client::Render::Canvas CanvasOf(PartyPiece piece)
{
    return piece == PartyPiece::Request || piece == PartyPiece::Score ? Client::Render::Canvas::Hud
                                                                      : Client::Render::Canvas::Right;
}

class PartyViewTest : public Client::Tests::GoldenDataTest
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

    // The state's piece drawn by the HUD's function, with no ports.
    static void DrawThePiece(PartyScene& scene, const PartyState& state)
    {
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::PartyContextOf(scene);
        const Client::Ui::HudCanvasScope canvas(context, CanvasOf(state.piece));
        constexpr std::int32_t PartyLeft = 0x1c2;
        switch (state.piece)
        {
        case PartyPiece::Window:
        case PartyPiece::List:
        {
            const auto drawn = Client::Party::DrawThePartyWindow(context, panels, PartyLeft, 0);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Life:
        {
            const auto drawn = Client::Party::DrawThePartyLife(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Commands:
        {
            const auto drawn = Client::Hud::DrawTheCommandsWindow(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        case PartyPiece::Score:
            Client::Social::DrawTheDuelScore(context, panels);
            return;
        case PartyPiece::Request:
        {
            const auto drawn = Client::Social::DrawTheDuelRequest(context);
            EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
            return;
        }
        }
    }

    // The vertices and the hand-off of `state` on `screen`, drawn by the HUD's function.
    RecordedCase Drawn(const PartyState& state, Client::Core::PixelSize screen)
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        DrawThePiece(scene, state);
        return RecordedCase{.name = std::format("{} {}", state.name, PieceName(state.piece)),
                            .screen = screen,
                            .vertices = Client::Tests::VerticesOf(
                                scene.sprites, [&scene](std::optional<Client::Render::TextureSlot> slot)
                                { return Client::Tests::InventoryTextureName(scene.store, slot); }),
                            .handOff = Client::Tests::HandOffOf(scene.sprites)};
    }

    // What the piece leaves besides what it draws.
    std::string AfterOf(const PartyState& state, Client::Core::PixelSize screen)
    {
        PartyScene scene(m_data);
        scene.sprites.Begin(screen);
        state.setUp(scene);
        DrawThePiece(scene, state);
        const Client::Kernel::HudState& hud = scene.world.Hud();
        return std::format("{} {} {}x{} rand={:08x} text={:08x} background={:08x} font={} measure={}x{} party={},{} "
                           "commands={},{}",
                           state.name, PieceName(state.piece), screen.width, screen.height, scene.random.State(),
                           Client::Render::BitsOf(hud.textColors.text),
                           Client::Render::BitsOf(hud.textColors.background), static_cast<int>(hud.dcFont),
                           hud.arrowsTextWidth, hud.arrowsTextHeight, hud.partyX, hud.partyY, hud.commandsX,
                           hud.commandsY);
    }

    std::vector<RecordedCase> DrawnEverywhere()
    {
        std::vector<RecordedCase> cases;
        for (const PartyState& state : Client::Tests::PartyStates)
        {
            for (const Client::Core::PixelSize screen : Client::Tests::PartyScreens)
                cases.push_back(Drawn(state, screen));
        }
        return cases;
    }

    Client::Tables::GameData m_data;
};

// Every state at both sizes draws the quads and leaves the batch as recorded before the split.
TEST_F(PartyViewTest, TheSplitDrawsTheSameWindows)
{
    const std::vector<RecordedCase> drawn = DrawnEverywhere();
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(PartyData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(PartyData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(PartyData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(PartyData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(PartyData("handoff.txt"));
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

// Every state at both sizes leaves the rand(), the DC's colors and font, the last measure and the corners as the ported
// drawing did (recorded before the split, data/party/after.txt).
TEST_F(PartyViewTest, TheFillsLeaveTheRandAndTheDcAsTheyWere)
{
    std::vector<std::string> lines;
    for (const PartyState& state : Client::Tests::PartyStates)
    {
        for (const Client::Core::PixelSize screen : Client::Tests::PartyScreens)
            lines.push_back(AfterOf(state, screen));
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(PartyData("after.txt"), lines, AfterHeader))
        ADD_FAILURE() << differ;
}
} // namespace
