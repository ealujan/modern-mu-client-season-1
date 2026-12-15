#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Ui/ChatInput.h"
#include "support/ChatScript.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The chat's script with the chat's ports (interface step 6, family 5, chat Task 3): the same presses as chat Task 1's
// recording, with the places the log and the input take read from the ports (the original's, as a document with the
// default skin gives them), while the HUD fills the views and the ported drawing draws them. Whatever the presses did
// with the ported chat they must do now (data/chat/presses.txt).
namespace
{
class ChatScenesTest : public Client::Tests::ChatScriptScene
{
protected:
    // The ports of a document that puts everything where the original has it.
    void InstallThePlaces()
    {
        Client::Chat::ChatPorts& ports = m_world->States().chat.ports;
        ports.place = [this](const Client::Chat::ChatViews&,
                             Client::Chat::ChatLayer) -> std::optional<Client::Chat::ChatPlace>
        {
            ++m_asked;
            return Client::Chat::ChatPlace{
                .log = {}, .message = Client::Ui::ChatMessageBox, .whisper = Client::Ui::ChatWhisperBox};
        };
    }

    std::size_t m_asked = 0;
};

// Every press of the script, the long message's stretch included, does what it did with the ported chat.
TEST_F(ChatScenesTest, ThePressesDoWhatTheyDid)
{
    InstallThePlaces();
    std::vector<std::string> played;
    for (const Client::Tests::Stretch& stretch : ChatScript())
    {
        for (std::string& line : PlayedStretch(stretch))
            played.push_back(std::move(line));
    }
    EXPECT_NE(std::ranges::find(played, "stretch mensaje-largo"), played.end());
    const std::vector<std::string> recorded =
        Client::Tests::ReadLines(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "chat" / "presses.txt");
    ASSERT_EQ(played.size(), recorded.size());
    for (std::size_t at = 0; at < played.size(); ++at)
        EXPECT_EQ(played[at], recorded[at]) << "line " << at;
    // The ports were asked in the frames: the log's place at each one, the input's with the chat open.
    EXPECT_GT(m_asked, played.size());
}
} // namespace
