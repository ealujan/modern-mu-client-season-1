#include "Gui/GuildWindows.h"

#include "Core/PixelSize.h"
#include "Guild/GuildState.h"
#include "Guild/GuildView.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuildDocuments.h"
#include "support/GuildScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// season1's guild documents against the ported drawing (social Task 6): each piece, drawn by the HUD's function with
// the documents' ports, gives the quads the ported drawing gave, with the colors, the art and the blends, and leaves
// the batch as it did, as recorded before the drawing was deleted (data/guild/quads.txt and handoff.txt); the windows
// lie where the game stood them with the layouts the steps had.
namespace Client::GameGui
{
namespace
{
using Tests::GuildCase;
using Tests::GuildPiece;
using Tests::GuildScene;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

std::filesystem::path GuildData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "guild" / name;
}

class Season1GuildTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::GuildArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(GuildData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(GuildData("handoff.txt")))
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

    // Each state whose piece `drawn` says a document draws, on `screen`, against the recorded ported drawing.
    void ExpectThePiecesOn(Core::PixelSize screen, const std::function<bool(GuildPiece)>& drawn)
    {
        Tests::GuildDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        std::size_t compared = 0;
        for (const GuildCase& state : Tests::GuildStates)
        {
            if (!drawn(state.piece))
                continue;
            const std::string key = Key(screen, std::format("{} {}", state.name, Tests::PieceName(state.piece)));
            SCOPED_TRACE(key);
            GuildScene scene(m_data);
            scene.sprites.Begin(screen);
            state.setUp(scene);
            const Guild::GuildPorts ports = windows.Ports(scene);
            scene.Guild().ports = &ports;
            windows.documents.list.ClearCommands();
            Tests::DrawTheGuildPiece(scene, state);
            scene.Guild().ports = nullptr;
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVertices(windows.Vertices(*m_art), quads->second.vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            ++compared;
        }
        Tests::ExpectNoWarning(windows.documents.sink);
        EXPECT_GT(compared, 0U);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

// Every state at both sizes: the same vertices, colors, art and blends as the ported drawing, and the batch left as it
// left it for the next piece.
TEST_F(Season1GuildTest, EachLayerDrawsAsThePortedGuild)
{
    const auto drawn = [](GuildPiece piece) { return piece == GuildPiece::War || piece == GuildPiece::Positions; };
    ExpectThePiecesOn(Xga, drawn);
    ExpectThePiecesOn(FullHd, drawn);
}
} // namespace
} // namespace Client::GameGui
