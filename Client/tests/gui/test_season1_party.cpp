#include "Gui/CommandsWindows.h"
#include "Gui/DuelWindows.h"
#include "Gui/PartyWindows.h"

#include "Core/PixelSize.h"
#include "Hud/CommandsView.h"
#include "Kernel/PartySlot.h"
#include "Kernel/WindowLayouts.h"
#include "Party/PartyView.h"
#include "Render/CanvasTransform.h"
#include "Social/DuelView.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/PartyDocuments.h"
#include "support/PartyPieces.h"
#include "support/PartyScenes.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <cmath>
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

// season1's party, commands and duel documents against the ported drawings (social Task 3): each piece, drawn by the
// HUD's function with the documents' ports, gives the quads the ported drawing gave, with the colors, the art and the
// blends, and leaves the batch as it did, as recorded before the drawings were deleted (data/party/quads.txt and
// handoff.txt); the windows lie where the game stood them with the layouts the steps had; the duel's zones are the
// steps' rectangles. The scenes' check that the next ported piece gets the same batch state (the brief's
// TheNextPortedPieceGetsTheSameState) is EachLayerDrawsAsThePortedWindows' hand-off comparison, through
// support/PartyDocuments.h's port; the backends' flush keeps the colour and blend the batch had, so it holds there too.
namespace Client::GameGui
{
namespace
{
using Tests::PartyPiece;
using Tests::PartyScene;
using Tests::PartyState;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path PartyData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "party" / name;
}

// A zone's box in the reference, half open.
struct Box
{
    std::string_view zone;
    glm::vec2 topLeft;
    glm::vec2 bottomRight;
};

// Whether `point` is within 3 units of one of the box's edges (the walk reads every pixel there, a few inside).
bool NearAnEdge(const Box& box, glm::vec2 point)
{
    constexpr float Reach = 3.0f;
    const auto near = [](float value, float edge) { return std::abs(value - edge) <= Reach; };
    return near(point.x, box.topLeft.x) || near(point.x, box.bottomRight.x) || near(point.y, box.topLeft.y) ||
           near(point.y, box.bottomRight.y);
}

class Season1PartyTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::PartyArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(PartyData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(PartyData("handoff.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_handOffs.emplace(std::move(key), recorded.handOff);
        }
        ASSERT_FALSE(m_quads.empty());
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{}x{} {}", screen.width, screen.height, name);
    }

    // Each state's piece, drawn by the HUD's function with the documents' ports, against the recorded ported drawing.
    void ExpectThePiecesOn(Core::PixelSize screen)
    {
        Tests::PartyDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        std::size_t drawn = 0;
        for (const PartyState& state : Tests::PartyStates)
        {
            const std::string key = Key(screen, std::format("{} {}", state.name, Tests::PieceName(state.piece)));
            SCOPED_TRACE(key);
            PartyScene scene(m_data);
            scene.sprites.Begin(screen);
            state.setUp(scene);
            const glm::vec2 mouse{static_cast<float>(scene.mouse.x), static_cast<float>(scene.mouse.y)};
            Tests::PartyPortsSet ports = windows.Ports(mouse);
            windows.documents.list.ClearCommands();
            Tests::DrawThePiece(scene, state, &ports);
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVertices(Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art),
                                         quads->second.vertices);
            drawn += quads->second.vertices.empty() ? 0U : 1U;
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
        }
        Tests::ExpectNoWarning(windows.documents.sink);
        // Not vacuous: all but the closed request, the score without a duel and the list without members draw.
        EXPECT_EQ(drawn, Tests::PartyStates.size() - 3);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

// Every state at both sizes: the same vertices, colors, art and blends as the ported drawings, and the batch left as
// they left it for the next piece.
TEST_F(Season1PartyTest, EachLayerDrawsAsThePortedWindows)
{
    ExpectThePiecesOn(Xga);
    ExpectThePiecesOn(FullHd);
}

// The view a piece's HUD function showed, kept.
struct Kept
{
    std::optional<Party::PartyView> party;
    std::optional<Hud::CommandsView> commands;
};

class Season1PartyPlaceTest : public Season1PartyTest
{
protected:
    // The views of an open party and of the commands, as the HUD fills them.
    Kept ViewsOf(Core::PixelSize screen)
    {
        Kept kept;
        for (const std::string_view name : {"leading", "no-choice"})
        {
            const auto state = std::ranges::find(Tests::PartyStates, name, &PartyState::name);
            if (state == Tests::PartyStates.end())
            {
                ADD_FAILURE() << name;
                continue;
            }
            PartyScene scene(m_data);
            scene.sprites.Begin(screen);
            state->setUp(scene);
            Tests::PartyPortsSet ports;
            ports.party.show = [&kept](Party::PartyLayer, const Party::PartyView& view) { kept.party = view; };
            ports.commands.show = [&kept](const Hud::CommandsView& view) { kept.commands = view; };
            Tests::DrawThePiece(scene, *state, &ports);
        }
        return kept;
    }

    // The corner (450, 0) and the layouts the steps had, on `screen`.
    void ExpectTheOriginalsPlace(Tests::PartyDocuments& windows, const Kept& kept)
    {
        SCOPED_TRACE(std::format("{}x{}", windows.screen.width, windows.screen.height));
        const Render::CanvasTransform right = Tests::CanvasFor(windows.screen, Render::Canvas::Right);
        ASSERT_TRUE(kept.party.has_value());
        ASSERT_TRUE(kept.commands.has_value());
        // Five members, so that the kick zones of slots 3 and 4 are read from the document too.
        Party::PartyView five = *kept.party;
        ASSERT_FALSE(five.members.empty());
        five.members.resize(Kernel::PartySlots, five.members.front());
        const std::optional<Party::PartyPlace> party = windows.party->Place(five, right);
        ASSERT_TRUE(party.has_value());
        EXPECT_EQ(party->x, 450);
        EXPECT_EQ(party->y, 0);
        EXPECT_EQ(party->layout, Kernel::PartyLayout{});
        const std::optional<Hud::CommandsPlace> commands = windows.commands->Place(*kept.commands, right);
        ASSERT_TRUE(commands.has_value());
        EXPECT_EQ(commands->x, 450);
        EXPECT_EQ(commands->y, 0);
        EXPECT_EQ(commands->layout, Kernel::CommandsLayout{});
        Tests::ExpectNoWarning(windows.documents.sink);
    }
};

TEST_F(Season1PartyPlaceTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::PartyDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        ExpectTheOriginalsPlace(windows, ViewsOf(screen));
    }
}

TEST_F(Season1PartyPlaceTest, TheLayoutFollowsAResize)
{
    Tests::PartyDocuments windows(Xga);
    ASSERT_TRUE(windows.Opened());
    const Kept kept = ViewsOf(Xga);
    ExpectTheOriginalsPlace(windows, kept);

    windows.documents.host->Resize(Hd900);
    windows.screen = Hd900;

    ExpectTheOriginalsPlace(windows, kept);
}

TEST_F(Season1PartyPlaceTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::PartyDocuments windows(FullHd);
    ASSERT_TRUE(windows.Opened());
    const Kept kept = ViewsOf(FullHd);
    ExpectTheOriginalsPlace(windows, kept);

    const Tests::ScopedInterfaceScale larger(150);
    windows.documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(windows, kept);
}

// The request's zones are the rectangles the step compared the mouse with, half open, on the Hud canvas: duelo
// 213..426 x 110..280, si 237..307 x 250..271, no 332..402 x 250..271. The walk goes to x 430, past duelo's right
// edge (the brief's band ends at 420).
TEST_F(Season1PartyPlaceTest, TheDuelZonesAreTheSteps)
{
    constexpr Box Boxes[]{
        {"duelo", {213, 110}, {426, 280}}, {"si", {237, 250}, {307, 271}}, {"no", {332, 250}, {402, 271}}};
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::PartyDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        const Render::CanvasTransform hud = Tests::CanvasFor(screen, Render::Canvas::Hud);
        Social::DuelView view;
        view.request.shown = true;
        view.request.name = "[Abcdefghij]";
        windows.duel->Show(Social::DuelLayer::Request, view, hud);
        int wrong = 0;
        std::string first;
        for (const Box& box : Boxes)
        {
            for (float y = Tests::PixelOf(hud, {200, 100}).y; y <= Tests::PixelOf(hud, {430, 290}).y; y += 1.0f)
            {
                for (float x = Tests::PixelOf(hud, {200, 100}).x; x <= Tests::PixelOf(hud, {430, 290}).x; x += 1.0f)
                {
                    const glm::vec2 reference = hud.ToReference({x, y});
                    if (!NearAnEdge(box, reference) && (static_cast<int>(x) % 7 != 0 || static_cast<int>(y) % 7 != 0))
                        continue;
                    const bool in = reference.x >= box.topLeft.x && reference.x < box.bottomRight.x &&
                                    reference.y >= box.topLeft.y && reference.y < box.bottomRight.y;
                    static_cast<void>(windows.documents.host->MouseMove({x, y}));
                    if (windows.duel->InZone(box.zone) != in && ++wrong == 1)
                        first = std::format("{} at {}, {} on {}x{}", box.zone, x, y, screen.width, screen.height);
                }
            }
        }
        EXPECT_EQ(wrong, 0) << first;
    }
}
} // namespace
} // namespace Client::GameGui
