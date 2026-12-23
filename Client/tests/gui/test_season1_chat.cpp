#include "Gui/ChatWindows.h"

#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Gui/GuiBox.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/EditView.h"
#include "support/BarArt.h"
#include "support/ChatDocuments.h"
#include "support/ChatScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <format>
#include <map>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's chat documents against the ported drawing (chat Task 5): each state of the log and the input, read from the
// HUD's own frame with the documents' ports, gives the quads, the hand-off and the frame's writes that chat Task 1
// recorded before the drawing was deleted (data/chat/quads.txt, handoff.txt and after.txt); the zones are the boxes the
// log's step and the input's EDITs had.
namespace Client::GameGui
{
namespace
{
using Chat::ChatLayer;
using Tests::ChatState;
using Tests::DrawnChat;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path ChatData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "chat" / name;
}

// The lines of `name`, by their state and size.
std::map<std::string, std::string> LinesByCase(std::string_view name)
{
    std::map<std::string, std::string> lines;
    for (const std::string& line : Tests::ReadLines(ChatData(name)))
        lines.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    return lines;
}

// The texts of a recorded line, in UTF-8. The ported EDITs drew their whole text again for each caret or selection
// piece, so the repeats in a row are one.
std::vector<std::string> RecordedTexts(std::string_view line)
{
    const std::size_t from = line.rfind(" texts[") + std::string_view(" texts[").size();
    std::vector<std::string> texts;
    for (const auto part : std::views::split(line.substr(from, line.rfind(']') - from), ','))
    {
        const std::string_view hex(part.begin(), part.end());
        std::string bytes;
        for (std::size_t at = 0; at + 1 < hex.size(); at += 2)
        {
            unsigned byte = 0;
            std::from_chars(hex.data() + at, hex.data() + at + 2, byte, 16);
            bytes.push_back(static_cast<char>(byte));
        }
        if (!bytes.empty())
            texts.push_back(Core::DecodeWindows1252(bytes));
    }
    const auto repeats = std::ranges::unique(texts);
    texts.erase(repeats.begin(), repeats.end());
    return texts;
}

// A field's text from its first column in view, as the ported EDIT drew it: a column is a letter, which may take two
// bytes of the UTF-8.
std::string InView(const Ui::EditView& field)
{
    std::size_t at = 0;
    for (int column = 0; column < field.firstColumn && at < field.text.size(); ++column)
    {
        ++at;
        while (at < field.text.size() && (static_cast<unsigned char>(field.text[at]) & 0xc0U) == 0x80U)
            ++at;
    }
    return field.text.substr(at);
}

// The texts the input's document shows, in the ported drawing's order.
std::vector<std::string> ShownTexts(const Chat::ChatInputView& view)
{
    std::vector<std::string> texts;
    if (view.fieldsShown)
        texts = {InView(view.message), InView(view.whisper)};
    for (const auto& [top, name] : view.whisperNames)
        texts.push_back(name);
    std::erase(texts, std::string());
    const auto repeats = std::ranges::unique(texts);
    texts.erase(repeats.begin(), repeats.end());
    return texts;
}

// The line without its texts, which are compared apart (ShownTexts).
std::string WithoutTheTexts(const std::string& line)
{
    return line.substr(0, line.rfind(" texts["));
}

class Season1ChatTest : public Tests::GoldenDataTest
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
        for (RecordedCase& recorded : Tests::ReadRecordedCases(ChatData("quads.txt")))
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

    // `state` in the HUD's frame with the documents' ports.
    DrawnChat Drawn(Tests::ChatDocuments& chat, const ChatState& state)
    {
        m_input = {};
        return Tests::DrawnChatState(state, chat.screen, m_data,
                                     [this, &chat](Tests::ChatScene& scene)
                                     {
                                         Chat::ChatPorts ports = chat.Ports(*m_art);
                                         ports.show =
                                             [this, show = ports.show](ChatLayer layer, const Chat::ChatViews& views)
                                         {
                                             if (layer == ChatLayer::Input)
                                                 m_input = views.input;
                                             show(layer, views);
                                         };
                                         scene.world.States().chat.ports = std::move(ports);
                                     });
    }

    void ExpectTheLayerOn(Core::PixelSize screen, std::size_t& drawn, std::size_t& texts)
    {
        // The recording's frame has no Hud scope: its input is on the batch's own canvas.
        Tests::ChatDocuments chat(screen, Render::Canvas::Stretch);
        ASSERT_TRUE(chat.Opened());
        for (const ChatState& state : Tests::ChatStates())
        {
            const std::string key = Key(screen, state.name);
            SCOPED_TRACE(key);
            const DrawnChat one = Drawn(chat, state);
            const auto quads = m_quads.find(key);
            ASSERT_NE(quads, m_quads.end());
            const ChatLayer layer = state.piece == Tests::ChatPiece::Log ? ChatLayer::Log : ChatLayer::Input;
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(chat.Drawn(layer), quads->second.vertices);
            drawn += quads->second.vertices.empty() ? 0U : 1U;
            EXPECT_EQ(one.drawn.handOff, quads->second.handOff);
            const std::string handOff =
                std::format("{} in {} | out {}", key, one.in ? Tests::HandOffText(*one.in) : std::string("-"),
                            Tests::HandOffText(one.drawn.handOff));
            EXPECT_EQ(handOff, m_handOffs[key]);
            const std::string after = std::format("{} {}", key, one.after);
            if (layer == ChatLayer::Log)
                EXPECT_EQ(after, m_afters[key]);
            else
            {
                EXPECT_EQ(WithoutTheTexts(after), WithoutTheTexts(m_afters[key]));
                const std::vector<std::string> shown = ShownTexts(m_input);
                EXPECT_EQ(shown, RecordedTexts(m_afters[key]));
                texts += shown.size();
            }
        }
        Tests::ExpectNoWarning(chat.documents.sink);
    }

    Tables::GameData m_data;
    // The input's view at the last drawn state.
    Chat::ChatInputView m_input;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, std::string> m_handOffs;
    std::map<std::string, std::string> m_afters;
};

// Every state of the log and the input at both sizes: the same vertices, colors, art and blends as the ported drawing,
// and the batch and the frame left as it left them for the next piece.
TEST_F(Season1ChatTest, EachLayerDrawsAsThePortedChat)
{
    std::size_t drawn = 0;
    std::size_t texts = 0;
    ExpectTheLayerOn(Xga, drawn, texts);
    ExpectTheLayerOn(FullHd, drawn, texts);
    EXPECT_GT(texts, 0U);
    // Not vacuous: only the empty logs and the closed input draw nothing.
    EXPECT_GT(drawn, Tests::ChatStates().size());
}

struct Box
{
    std::string_view zone;
    int index;
    float left;
    float top;
    float width;
    float height;
};

void ExpectTheBox(const GameGui::ChatWindows& windows, ChatLayer layer, const Box& expected)
{
    SCOPED_TRACE(std::format("{} {}", expected.zone, expected.index));
    const std::optional<Gui::GuiBox> box = windows.ZoneBox(layer, expected.zone, expected.index);
    ASSERT_TRUE(box.has_value());
    EXPECT_EQ(box->left, expected.left);
    EXPECT_EQ(box->top, expected.top);
    EXPECT_EQ(box->right, expected.left + expected.width);
    EXPECT_EQ(box->bottom, expected.top + expected.height);
}

class Season1ChatPlaceTest : public Season1ChatTest
{
protected:
    // The views of a log in its window with rows and a scrolled bar, as the HUD fills them.
    Chat::ChatViews ViewsOf(std::string_view name)
    {
        const auto states = Tests::ChatStates();
        const auto state = std::ranges::find(states, name, &ChatState::name);
        EXPECT_NE(state, states.end());
        Chat::ChatViews views;
        if (state == states.end())
            return views;
        static_cast<void>(Tests::DrawnChatState(*state, FullHd, m_data,
                                                [&views](Tests::ChatScene& scene)
                                                {
                                                    scene.world.States().chat.ports.show =
                                                        [&views](ChatLayer layer, const Chat::ChatViews& shown)
                                                    {
                                                        if (layer == ChatLayer::Log)
                                                            views.log = shown.log;
                                                        else
                                                            views.input = shown.input;
                                                    };
                                                }));
        return views;
    }

    // Each zone is the box the log's step tests with its constants, and the place read from them is the original's.
    static void ExpectTheOriginalsBoxes(Tests::ChatDocuments& chat, const Chat::ChatViews& views)
    {
        SCOPED_TRACE(std::format("{}x{}", chat.screen.width, chat.screen.height));
        const auto place = chat.windows->Place(views, ChatLayer::Log, chat.On(ChatLayer::Log, views));
        ASSERT_TRUE(place.has_value());
        EXPECT_EQ(place->log, Kernel::ChatLogLayout{});
        const Chat::ChatLogView& log = views.log;
        const auto x = static_cast<float>(log.x);
        const auto right = static_cast<float>(log.x + log.width);
        const auto top = static_cast<float>(log.frameY - log.height);
        const auto bottom = static_cast<float>(log.frameY);
        const auto width = static_cast<float>(log.width);
        const auto height = static_cast<float>(log.height);
        const std::array<Box, 9> boxes{{{"chatLog", -1, x, top, width, height},
                                        {"upArrow", -1, right - 21, top + 8, 13, 13},
                                        {"downArrow", -1, right - 21, bottom - 21, 13, 13},
                                        {"topEdge", -1, x, top, width, 8},
                                        {"resize", -1, right - 30, bottom - 6, 33, height - 2},
                                        {"buttonsArea", -1, 160, 436, 320, 50},
                                        {"button", 0, 295, 417, 16, 16},
                                        {"button", 1, 313, 417, 16, 16},
                                        {"button", 2, 331, 417, 16, 16}}};
        for (const Box& box : boxes)
            ExpectTheBox(*chat.windows, ChatLayer::Log, box);
        const std::optional<Gui::GuiBox> track = chat.windows->ZoneBox(ChatLayer::Log, "track");
        ASSERT_TRUE(track.has_value());
        EXPECT_EQ(track->left, right - 19);
        Tests::ExpectNoWarning(chat.documents.sink);
    }
};

// The boxes are the step's constants at both sizes, after the window is resized, and at 75 % and 150 %, in the window
// and out of it.
TEST_F(Season1ChatPlaceTest, TheLogsLayoutIsTheOriginals)
{
    const std::array<Chat::ChatViews, 2> views{ViewsOf("log-in-scrolled"), ViewsOf("log-out-types-a")};
    ASSERT_TRUE(views[0].log.framed);
    ASSERT_FALSE(views[1].log.framed);
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::ChatDocuments chat(screen);
        ASSERT_TRUE(chat.Opened());
        for (const Chat::ChatViews& one : views)
            ExpectTheOriginalsBoxes(chat, one);
        chat.documents.host->Resize(Hd900);
        chat.screen = Hd900;
        for (const Chat::ChatViews& one : views)
            ExpectTheOriginalsBoxes(chat, one);
    }
    for (const int percent : {75, 150})
    {
        const Tests::ScopedInterfaceScale scale(percent);
        Tests::ChatDocuments chat(FullHd);
        ASSERT_TRUE(chat.Opened());
        for (const Chat::ChatViews& one : views)
            ExpectTheOriginalsBoxes(chat, one);
    }
}

// A name whose colours come as data (heredado) takes them as they come while it blinks: the fill has swapped them.
TEST_F(Season1ChatPlaceTest, AnInheritedNameBlinksWithTheColoursItIsGiven)
{
    Chat::ChatViews views = ViewsOf("log-out-types-a");
    ASSERT_FALSE(views.log.rows.empty());
    Chat::ChatLogRow& row = views.log.rows.front();
    row.nameKind = row.textKind = Chat::InheritedKind;
    row.inheritedText = 0xff0000ffU;
    row.inheritedBackground = 0xff00ff00U;
    Tests::ChatDocuments chat(Xga);
    ASSERT_TRUE(chat.Opened());
    const Chat::ChatPorts ports = chat.Ports(*m_art);

    row.blinking = false;
    ports.show(ChatLayer::Log, views);
    const std::vector<Tests::DrawnVertex> still = chat.Drawn(ChatLayer::Log);
    row.blinking = true;
    ports.show(ChatLayer::Log, views);

    EXPECT_FALSE(still.empty());
    EXPECT_EQ(chat.Drawn(ChatLayer::Log), still);
}

// The two fields' zones are the EDITs' original boxes (0x4691e0).
TEST_F(Season1ChatPlaceTest, TheFieldsZonesAreTheOriginalBoxes)
{
    const Chat::ChatViews views = ViewsOf("input-open-empty");
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::ChatDocuments chat(screen);
        ASSERT_TRUE(chat.Opened());
        const auto place = chat.windows->Place(views, ChatLayer::Input, chat.On(ChatLayer::Input, views));
        ASSERT_TRUE(place.has_value());
        EXPECT_EQ(place->message, Ui::ChatMessageBox);
        EXPECT_EQ(place->whisper, Ui::ChatWhisperBox);
        ExpectTheBox(*chat.windows, ChatLayer::Input, {"messageField", -1, 193, 422, 180, 14});
        ExpectTheBox(*chat.windows, ChatLayer::Input, {"whisperField", -1, 376, 422, 50, 14});
    }
}
// The recorded states that the documents are held to are each a case of their own.
TEST(Season1ChatStatesTest, NoTwoStatesDrawTheSame)
{
    Tests::ExpectNoTwinStates(Tests::ChatStates(), ChatData("").parent_path());
}
} // namespace
} // namespace Client::GameGui
