#include "Core/PixelSize.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/FriendDocuments.h"
#include "support/FriendScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <functional>
#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's old window documents against the ported drawing (social Task 8): each window, drawn by the walk with the
// documents as `show`, gives the quads the ported drawing gave, with the colors, the art and the blends, and leaves the
// batch as it did, as recorded before the drawing was deleted (data/friends/quads.txt and handoff.txt). A window whose
// document has not landed is drawn by the temporary drawing, in its turn.
namespace Client::GameGui
{
namespace
{
using Tests::FriendCase;
using Tests::RecordedCase;

std::filesystem::path FriendsData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / name;
}

std::string Key(Core::PixelSize screen, std::string_view name)
{
    return std::format("{}x{} {}", screen.width, screen.height, name);
}

class Season1FriendsTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::FriendArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(FriendsData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
    }

    // The recorded pieces of a state, split where a portrait is drawn: "<state> windows", then " part N" for each.
    std::vector<const RecordedCase*> RecordedOf(const FriendCase& state, Core::PixelSize screen, std::size_t parts)
    {
        const std::string name = std::format("{} {}", state.name, Tests::PieceName(state.piece));
        std::vector<const RecordedCase*> recorded;
        for (std::size_t part = 0; part < parts; ++part)
        {
            const auto found = m_quads.find(Key(screen, parts == 1 ? name : std::format("{} part {}", name, part)));
            EXPECT_NE(found, m_quads.end());
            if (found != m_quads.end())
                recorded.push_back(&found->second);
        }
        return recorded;
    }

    // Every window state on `screen` for which `wanted` says so, against the recording.
    template <typename Wanted> void ExpectTheWindowsOn(Core::PixelSize screen, const Wanted& wanted)
    {
        std::size_t compared = 0;
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || !wanted(state))
                continue;
            SCOPED_TRACE(Key(screen, state.name));
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            const Tests::FriendDocuments::Drawn drawn = documents.DrawTheWindows(scene, *m_art);
            const std::vector<const RecordedCase*> recorded = RecordedOf(state, screen, drawn.cuts.size() + 1);
            ASSERT_EQ(recorded.size(), drawn.cuts.size() + 1);
            std::size_t from = 0;
            for (std::size_t part = 0; part < recorded.size(); ++part)
            {
                const std::size_t to = part < drawn.cutAt.size() ? drawn.cutAt[part] : drawn.vertices.size();
                const std::vector<Tests::DrawnVertex> piece(drawn.vertices.begin() + static_cast<std::ptrdiff_t>(from),
                                                            drawn.vertices.begin() + static_cast<std::ptrdiff_t>(to));
                Tests::ExpectTheSameVertices(piece, recorded[part]->vertices);
                const Tests::BatchHandOff left =
                    part < drawn.cuts.size() ? drawn.cuts[part].handOff : Tests::HandOffOf(scene.sprites);
                EXPECT_EQ(left, recorded[part]->handOff) << "part " << part;
                from = to;
            }
            Tests::ExpectNoWarning(documents.documents.sink);
            ++compared;
        }
        EXPECT_GT(compared, 0U);
    }

    // The vertices the documents draw for the window state `name` on `screen`.
    std::vector<Tests::DrawnVertex> DocumentsDraw(Core::PixelSize screen, std::string_view name)
    {
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Windows || state.name != name)
                continue;
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            EXPECT_TRUE(documents.Opened());
            return documents.DrawTheWindows(scene, *m_art).vertices;
        }
        ADD_FAILURE() << name;
        return {};
    }

    // The leftmost x of the vertices that draw art (not texts).
    static float LeftOf(const std::vector<Tests::DrawnVertex>& vertices)
    {
        float left = 1.0e9f;
        for (const Tests::DrawnVertex& vertex : vertices)
            left = std::min(left, std::bit_cast<float>(vertex.bits[0]));
        return left;
    }

    // The names of the texts (the textures that are not art) the vertices draw.
    static std::set<std::string> TextsOf(const std::vector<Tests::DrawnVertex>& vertices)
    {
        std::set<std::string> texts;
        for (const Tests::DrawnVertex& vertex : vertices)
        {
            if (!vertex.texture.empty() && !vertex.texture.ends_with(".tga") && !vertex.texture.ends_with(".jpg"))
                texts.insert(vertex.texture);
        }
        return texts;
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
};

// Every state: the kinds whose documents have not landed are drawn by the temporary drawing, in their turn.
bool EveryState(const FriendCase& /*state*/)
{
    return true;
}
} // namespace

// The bar's friends icons, 144 states (six variants over 24 frames of the blink), against the recording.
TEST_F(Season1FriendsTest, TheIconsDrawAsThePortedOnes)
{
    std::size_t compared = 0;
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        for (const FriendCase& state : Tests::FriendStates())
        {
            if (state.piece != Tests::FriendPiece::Icons)
                continue;
            SCOPED_TRACE(Key(screen, state.name));
            Tests::FriendScene scene(m_data, screen);
            state.setUp(scene);
            Tests::FriendDocuments documents(screen);
            ASSERT_TRUE(documents.Opened());
            const std::vector<Tests::DrawnVertex> drawn = documents.DrawTheIcons(scene, *m_art, state.frames);
            const auto recorded = m_quads.find(Key(screen, std::format("{} icons", state.name)));
            ASSERT_NE(recorded, m_quads.end());
            Tests::ExpectTheSameVertices(drawn, recorded->second.vertices);
            Tests::ExpectNoWarning(documents.documents.sink);
            ++compared;
        }
    }
    EXPECT_EQ(compared, 288U);
}

TEST_F(Season1FriendsTest, EachWindowDrawsAsThePortedOne)
{
    ExpectTheWindowsOn({1024, 768}, EveryState);
    ExpectTheWindowsOn({1920, 1080}, EveryState);
}

// Two chats open at once draw each its own texts: the texts of the pair are the recorded ones, and more than one
// chat's.
TEST_F(Season1FriendsTest, TwoChatsDrawTheirOwnTexts)
{
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        ExpectTheWindowsOn(screen, [](const FriendCase& state) { return state.name == "chats-two"; });
        const std::set<std::string> two = TextsOf(DocumentsDraw(screen, "chats-two"));
        const std::set<std::string> one = TextsOf(DocumentsDraw(screen, "chat-two-members"));
        EXPECT_GT(two.size(), one.size());
    }
}

// A window the player dragged or resized draws where the game moved it: the recorded vertices, and not where it began.
TEST_F(Season1FriendsTest, ADraggedWindowDrawsWhereTheGameMovedIt)
{
    for (const Core::PixelSize screen : Tests::FriendScreens)
    {
        ExpectTheWindowsOn(screen,
                           [](const FriendCase& state)
                           {
                               return state.name == "friends-dragged" || state.name == "friends-resized" ||
                                      state.name == "letter-read-dragged" || state.name == "letter-write-dragged";
                           });
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "friends-dragged")), LeftOf(DocumentsDraw(screen, "friends-12")));
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "letter-read-dragged")), LeftOf(DocumentsDraw(screen, "letter-read")));
        EXPECT_NE(LeftOf(DocumentsDraw(screen, "letter-write-dragged")), LeftOf(DocumentsDraw(screen, "letter-write")));
    }
}
} // namespace Client::GameGui
