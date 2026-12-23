#include "Chat/ChatRuntime.h"
#include "Core/PixelSize.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/ChatScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/MessageDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's message documents against the ported drawing (chat Task 7): each state of the message area and the centred
// notices, in the game, the login and the selection, gives the quads, the hand-off and the writes that chat Task 1
// recorded before the drawing was deleted (data/messages/quads.txt, handoff.txt and after.txt).
namespace Client::GameGui
{
namespace
{
using Tests::ChatState;
using Tests::DrawnChat;
using Tests::RecordedCase;

std::filesystem::path MessagesData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "messages" / name;
}

// The lines of `name`, by their state and size.
std::map<std::string, std::string> LinesByCase(std::string_view name)
{
    std::map<std::string, std::string> lines;
    for (const std::string& line : Tests::ReadLines(MessagesData(name)))
        lines.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    return lines;
}

class Season1MessagesTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::ChatArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(MessagesData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
        m_handOffs = LinesByCase("handoff.txt");
        m_afters = LinesByCase("after.txt");
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{} {}x{}", name, screen.width, screen.height);
    }

    void ExpectTheStatesOn(Core::PixelSize screen, std::size_t& drawn)
    {
        Tests::MessageDocuments messages(screen);
        ASSERT_TRUE(messages.Opened());
        for (const ChatState& state : Tests::MessageStates())
        {
            const std::string key = Key(screen, state.name);
            SCOPED_TRACE(key);
            const DrawnChat one =
                Tests::DrawnChatState(state, screen, m_data, [this, &messages](Tests::ChatScene& scene)
                                      { scene.world.States().chat.messagePorts = messages.Ports(scene, *m_art); });
            const auto quads = m_quads.find(key);
            ASSERT_NE(quads, m_quads.end());
            // The documents drew, not the batch.
            EXPECT_TRUE(one.drawn.vertices.empty());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(messages.drawn, quads->second.vertices);
            drawn += quads->second.vertices.empty() ? 0U : 1U;
            EXPECT_EQ(one.drawn.handOff, quads->second.handOff);
            EXPECT_EQ(std::format("{} in - | out {}", key, Tests::HandOffText(one.drawn.handOff)), m_handOffs[key]);
            EXPECT_EQ(std::format("{} {}", key, one.after), m_afters[key]);
        }
        Tests::ExpectNoWarning(messages.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, std::string> m_handOffs;
    std::map<std::string, std::string> m_afters;
};

// Every state of the area and the notices at both sizes and in the three scenes: the same vertices, colors and blends
// as the ported drawing, and the batch and the frame left as it left them for the next piece.
TEST_F(Season1MessagesTest, EachLayerDrawsAsThePortedMessages)
{
    std::size_t drawn = 0;
    ExpectTheStatesOn({1024, 768}, drawn);
    ExpectTheStatesOn({1920, 1080}, drawn);
    // Not vacuous: only the empty states draw nothing.
    EXPECT_GT(drawn, Tests::MessageStates().size());
}
} // namespace
} // namespace Client::GameGui
