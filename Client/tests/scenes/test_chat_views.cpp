#include "Chat/ChatDrawing.h"
#include "Chat/ChatRuntime.h"
#include "Chat/ChatViews.h"
#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Render/PackedColor.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Ui/OldWindowBase.h"
#include "Ui/Widget.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <bit>
#include <functional>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chat log and the chat input as views (interface step 6, family 5, chat Task 3): what the HUD's stages 17 and 22
// fill, and that the ported drawing of a view draws what chat Task 1 recorded (data/chat/), so that the documents that
// draw the views later are checked against the same data.
namespace
{
using Client::Chat::ChatLogRow;
using Client::Chat::ChatLogView;
using Client::Chat::ChatViews;
using Client::Tests::ChatState;
using Client::Tests::DrawnChat;

std::filesystem::path DataOf(std::string_view folder, std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / folder / name;
}

// What the HUD hands the chat's ports in a state: the log's view and the input's, as they were when `show` was called.
struct Shown
{
    std::optional<ChatViews> log;
    std::optional<ChatViews> input;
    // What the fill wrote in the frame, read when the view was shown.
    Client::Ui::ChatLogFrame frame;
};

// The ports as a document with the original's places would be: the views are drawn by the ported drawing, the places
// are the original's, and `shown` keeps what was handed over.
void InstallThePorts(Client::Tests::ChatScene& scene, Shown& shown)
{
    Client::Chat::ChatPorts& ports = scene.world.States().chat.ports;
    ports.place = [](const ChatViews&, Client::Chat::ChatLayer) -> std::optional<Client::Chat::ChatPlace>
    {
        return Client::Chat::ChatPlace{
            .log = {}, .message = Client::Ui::ChatMessageBox, .whisper = Client::Ui::ChatWhisperBox};
    };
    ports.show = [&scene, &shown](Client::Chat::ChatLayer layer, const ChatViews& views)
    {
        if (layer == Client::Chat::ChatLayer::Log)
        {
            shown.log = views;
            shown.frame = scene.world.Hud().chatFrame;
            Client::Chat::DrawTheChatLogView(views.log, scene.sprites, scene.text);
            return;
        }
        shown.input = views;
        Client::Chat::DrawTheChatInputView(views.input, scene.world.ChatInput(), scene.sprites, scene.text);
    };
}

class ChatViewsTest : public Client::Tests::GoldenDataTest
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

    // `state` at 1920 x 1080 as the HUD's frame draws it with the chat's ports, and what the ports were given.
    Shown ShownBy(std::string_view name)
    {
        const auto states = Client::Tests::ChatStates();
        const auto state = std::ranges::find_if(states, [name](const ChatState& one) { return one.name == name; });
        EXPECT_NE(state, states.end()) << name;
        Shown shown;
        if (state != states.end())
        {
            static_cast<void>(Client::Tests::DrawnChatState(*state, Client::Tests::ChatScreens[1], m_data,
                                                            [&shown](Client::Tests::ChatScene& scene)
                                                            { InstallThePorts(scene, shown); }));
        }
        return shown;
    }

    const ChatLogRow* RowWithText(const ChatLogView& log, std::string_view text)
    {
        const auto row = std::ranges::find_if(log.rows, [text](const ChatLogRow& one) { return one.text == text; });
        return row == log.rows.end() ? nullptr : &*row;
    }

    Client::Tables::GameData m_data;
};

// The log in each state: its corner, its size, the bar and the buttons' alpha are what the fill wrote in the frame (the
// document reads the view and the step reads the frame, so they must be the same numbers, bit for bit).
TEST_F(ChatViewsTest, TheViewsHoldWhatTheChatDraws)
{
    for (const ChatState& state : Client::Tests::ChatStates())
    {
        if (state.piece != Client::Tests::ChatPiece::Log)
            continue;
        SCOPED_TRACE(state.name);
        const Shown shown = ShownBy(state.name);
        ASSERT_TRUE(shown.log.has_value());
        const ChatLogView& log = shown.log->log;
        const Client::Ui::ChatLogFrame& frame = shown.frame;
        EXPECT_EQ(log.x, frame.x);
        EXPECT_EQ(log.y, frame.y);
        EXPECT_EQ(log.width, frame.width);
        EXPECT_EQ(log.height, frame.height);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(log.buttonsAlpha), std::bit_cast<std::uint32_t>(frame.buttonsAlpha));
        if (log.framed)
        {
            EXPECT_EQ(std::bit_cast<std::uint32_t>(log.barTop), std::bit_cast<std::uint32_t>(frame.barTop));
            EXPECT_EQ(std::bit_cast<std::uint32_t>(log.barBottom), std::bit_cast<std::uint32_t>(frame.barBottom));
            EXPECT_EQ(std::bit_cast<std::uint32_t>(log.thumbY), std::bit_cast<std::uint32_t>(frame.thumbY));
            EXPECT_EQ(std::bit_cast<std::uint32_t>(log.thumbHeight), std::bit_cast<std::uint32_t>(frame.thumbHeight));
        }
    }
}

// Rows: the type decides the kinds and the bottom row is 16 above the corner, 13 for each row up.
TEST_F(ChatViewsTest, TheRowsHoldTheirKindsAndTops)
{
    const Shown shown = ShownBy("log-out-types-a");
    ASSERT_TRUE(shown.log.has_value());
    const ChatLogView& log = shown.log->log;
    EXPECT_FALSE(log.framed);
    ASSERT_EQ(log.rows.size(), 6u);
    const ChatLogRow* whisper = RowWithText(log, "susurro del tipo cero");
    const ChatLogRow* system = RowWithText(log, "sistema del tipo uno");
    const ChatLogRow* error = RowWithText(log, "error del tipo dos");
    const ChatLogRow* chat = RowWithText(log, "charla del tipo tres");
    const ChatLogRow* group = RowWithText(log, "grupo del tipo cuatro");
    const ChatLogRow* guild = RowWithText(log, "gremio del tipo cinco");
    ASSERT_TRUE(whisper && system && error && chat && group && guild);
    EXPECT_EQ(whisper->name, "Zorzal: ");
    EXPECT_EQ(whisper->nameKind, "susurro");
    EXPECT_EQ(whisper->textKind, "susurro");
    EXPECT_TRUE(system->name.empty());
    EXPECT_EQ(system->textKind, "sistema");
    EXPECT_EQ(error->textKind, "error");
    EXPECT_EQ(chat->nameKind, "charla");
    EXPECT_EQ(chat->textKind, "charla");
    EXPECT_EQ(group->nameKind, "grupo");
    EXPECT_EQ(guild->nameKind, "gremio");
    // 0x65 - 0x10 for the bottom row, 13 for each one up, each row once.
    std::vector<std::int32_t> tops;
    for (const ChatLogRow& row : log.rows)
        tops.push_back(row.top);
    std::ranges::sort(tops, std::greater<>());
    for (std::size_t at = 0; at < tops.size(); ++at)
        EXPECT_EQ(tops[at], 0x65 - 0x10 - 13 * static_cast<std::int32_t>(at));
    // The name's width is what the text starts after: "Zorzal: " is 8 letters of 6 columns in 640 x 480's units.
    EXPECT_GT(whisper->nameWidth, 0);
    EXPECT_EQ(system->nameWidth, 0);
}

// 0x45cbb0 has no case for the type 6's text: it draws with what it finds, which the row carries as data.
TEST_F(ChatViewsTest, TheTypeSixTextInheritsItsColours)
{
    const Shown shown = ShownBy("log-out-types-b");
    ASSERT_TRUE(shown.log.has_value());
    const ChatLogView& log = shown.log->log;
    ASSERT_EQ(log.rows.size(), 6u);
    Client::Render::Text::TextColors leaves{};
    bool known = false;
    int inherited = 0;
    for (const ChatLogRow& row : log.rows)
    {
        if (!row.name.empty())
        {
            const auto type = std::ranges::find(Client::Chat::ChatTypeKinds, row.nameKind);
            ASSERT_NE(type, Client::Chat::ChatTypeKinds.end()) << row.nameKind;
            leaves = Client::Chat::ChatTypeColors(static_cast<std::int32_t>(type - Client::Chat::ChatTypeKinds.begin()),
                                                  true)
                         .value();
            known = true;
        }
        if (row.textKind == Client::Chat::InheritedKind)
        {
            ++inherited;
            EXPECT_EQ(row.textKind, "heredado");
            if (known)
            {
                EXPECT_EQ(row.inheritedText, Client::Render::BitsOf(leaves.text)) << row.text;
                EXPECT_EQ(row.inheritedBackground, Client::Render::BitsOf(leaves.background)) << row.text;
            }
            leaves = {.text = Client::Render::PackedColor{row.inheritedText},
                      .background = Client::Render::PackedColor{row.inheritedBackground}};
        }
        else
        {
            const auto type = std::ranges::find(Client::Chat::ChatTypeKinds, row.textKind);
            ASSERT_NE(type, Client::Chat::ChatTypeKinds.end()) << row.textKind;
            leaves = Client::Chat::ChatTypeColors(static_cast<std::int32_t>(type - Client::Chat::ChatTypeKinds.begin()),
                                                  false)
                         .value();
            known = true;
            EXPECT_EQ(row.inheritedText, 0u);
        }
    }
    EXPECT_EQ(inherited, 3);
    // The named one carries the name's own colours: black on the guild's teal.
    const ChatLogRow* named = RowWithText(log, "aviso del gremio con nombre");
    ASSERT_NE(named, nullptr);
    EXPECT_EQ(named->nameKind, "aviso-gremio");
    EXPECT_EQ(named->inheritedText, 0xff000000u);
    EXPECT_EQ(named->inheritedBackground, 0xc800c8c8u);
}

// The arrows, the thumb and the buttons are kinds: under the mouse, pressed or neither.
TEST_F(ChatViewsTest, TheControlsAreKinds)
{
    EXPECT_EQ(ShownBy("log-in-scrolled").log->log.thumb, "normal");
    EXPECT_EQ(ShownBy("log-in-scrolled").log->log.upArrow, "normal");
    EXPECT_EQ(ShownBy("log-in-arrow-up-hover").log->log.upArrow, "encima");
    EXPECT_EQ(ShownBy("log-in-arrow-up-hover").log->log.downArrow, "normal");
    EXPECT_EQ(ShownBy("log-in-arrow-up-pressed").log->log.upArrow, "apretado");
    EXPECT_EQ(ShownBy("log-in-arrow-down-hover").log->log.downArrow, "encima");
    EXPECT_EQ(ShownBy("log-in-arrow-down-pressed").log->log.downArrow, "apretado");
    EXPECT_EQ(ShownBy("log-in-thumb-hover").log->log.thumb, "encima");
    EXPECT_EQ(ShownBy("log-in-thumb-dragged").log->log.thumb, "arrastrado");
    // `allFit` is "fewer visible than rows": every row fits, the step runs no track click and the thumb fills the
    // track.
    EXPECT_FALSE(ShownBy("log-in-scrolled").log->log.allFit);
    EXPECT_TRUE(ShownBy("log-in-not-scrolling").log->log.allFit);
    EXPECT_EQ(ShownBy("log-in-thumb-not-scrolling-hover").log->log.thumb, "encima");
    EXPECT_EQ(ShownBy("log-in-thumb-not-scrolling-pressed").log->log.thumb, "apretado");
    EXPECT_TRUE(ShownBy("log-in-top-edge-grabbed").log->log.gripPressed);
    EXPECT_FALSE(ShownBy("log-in-scrolled").log->log.gripPressed);

    using Buttons = std::array<std::string, 3>;
    EXPECT_EQ(ShownBy("buttons-hover-2").log->log.buttons, (Buttons{"normal", "encima", "normal"}));
    EXPECT_EQ(ShownBy("buttons-pressed-3").log->log.buttons, (Buttons{"normal", "normal", "apretado"}));
    EXPECT_EQ(ShownBy("buttons-f2-off").log->log.buttons[0], "apagado");
    EXPECT_EQ(ShownBy("buttons-f2-off-hover-1").log->log.buttons[0], "apagado");
    const ChatLogView hovered = ShownBy("buttons-hover-3").log->log;
    ASSERT_TRUE(hovered.help.has_value());
    EXPECT_EQ(*hovered.help, 2u);
    EXPECT_FALSE(hovered.helpText.empty());
    EXPECT_TRUE(hovered.buttonsShown);
    EXPECT_FALSE(ShownBy("buttons-chat-open").log->log.buttonsShown);
    EXPECT_EQ(ShownBy("buttons-hover-1").log->log.buttons[0], "encima");
}

// The filter's title is Text.bmd 754 and the words; with none there is no title.
TEST_F(ChatViewsTest, TheFilterTitleHoldsTheWords)
{
    EXPECT_TRUE(ShownBy("log-out-empty").log->log.filterTitle.empty());
    const std::string title = ShownBy("log-out-filter").log->log.filterTitle;
    EXPECT_NE(title.find(": hola"), std::string::npos) << title;
}

// The input: the box and the fields follow the chat, the EDITs' views hold their text, and the whisper names are the
// other places' (the empty ones too, because each leaves its size in 0x77f31b8).
TEST_F(ChatViewsTest, TheInputViewHoldsTheFields)
{
    const ChatViews closed = *ShownBy("input-closed").input;
    EXPECT_FALSE(closed.input.boxShown);
    EXPECT_FALSE(closed.input.fieldsShown);
    EXPECT_TRUE(closed.input.whisperNames.empty());

    const ChatViews typed = *ShownBy("input-typed-caret-on").input;
    EXPECT_TRUE(typed.input.boxShown);
    EXPECT_TRUE(typed.input.fieldsShown);
    EXPECT_EQ(typed.input.message.text, "hola \xC3\x91"
                                        "and\xC3\xBA");
    EXPECT_GE(typed.input.message.caretColumn, 0);
    EXPECT_EQ(ShownBy("input-typed-caret-off").input->input.message.caretColumn, -1);

    // Slot 1 is the chosen one and is skipped; each other slot is 15 apart from 0x1a6 against the chosen one.
    const ChatViews names = *ShownBy("input-whisper-last-empty").input;
    ASSERT_EQ(names.input.whisperNames.size(), 4u);
    const std::vector<std::pair<std::int32_t, std::string>> expected{
        {0x1a6 - 15, "Zorzal"}, {0x1a6 + 15, ""}, {0x1a6 + 30, "Tordo"}, {0x1a6 + 45, ""}};
    EXPECT_EQ(names.input.whisperNames, expected);
    EXPECT_TRUE(ShownBy("input-open-empty").input->input.whisperNames.empty());
    EXPECT_TRUE(ShownBy("input-whisper-mode-on").input->input.whisperMode);
    EXPECT_FALSE(ShownBy("input-whisper-mode-off").input->input.whisperMode);
}

// Whatever Windows-1252 the packets and the buffers bring reaches the view as UTF-8 (Core::DecodeWindows1252) and goes
// back to the drawing as the bytes the game had.
TEST_F(ChatViewsTest, TextsComeComposedInUtf8)
{
    const ChatViews log = *ShownBy("log-out-accents").log;
    const ChatViews names = *ShownBy("input-whisper-names").input;
    ASSERT_EQ(names.input.whisperNames.size(), 4u);
    EXPECT_EQ(names.input.whisperNames[0].second, "\xC3\x91"
                                                  "and\xC3\xBA");
    EXPECT_EQ(names.input.whisperNames[1].second, "Man\xC3\xA1");
    const ChatLogRow* question = RowWithText(log.log, "\xC2\xBF"
                                                      "Vamos a Devias ma\xC3\xB1"
                                                      "ana?");
    ASSERT_NE(question, nullptr);
    EXPECT_EQ(question->name, "\xC3\x91"
                              "and\xC3\xBA: ");
    const ChatLogRow* answer = RowWithText(log.log, "hola \xC3\xB1"
                                                    "and\xC3\xBA");
    ASSERT_NE(answer, nullptr);
    EXPECT_EQ(answer->name, "Man\xC3\xA1: ");
}

// ChatLogLayout{} is the original's constants, from the edges they hang from.
TEST(ChatLogLayoutTest, TheDefaultLayoutIsTheOriginals)
{
    const Client::Kernel::ChatLogLayout layout;
    using Box = Client::Kernel::LayoutBox;
    EXPECT_EQ(layout.upArrow, (Box{-0x15, 8, 13, 13}));
    EXPECT_EQ(layout.downArrow, (Box{-0x15, -0x15, 13, 13}));
    EXPECT_EQ(layout.barLeft, -0x13);
    EXPECT_EQ(layout.topEdge, (Box{0, 0, 0, 8}));
    EXPECT_EQ(layout.resize, (Box{-0x1e, -6, 0x21, -2}));
    EXPECT_EQ(layout.buttonsArea, (Box{0xa0, 0x1b4, 0x140, 0x32}));
    for (std::int32_t at = 0; at < 3; ++at)
        EXPECT_EQ(layout.buttons[static_cast<std::size_t>(at)], (Box{295 + 18 * at, 417, 16, 16})) << at;
    EXPECT_EQ(Client::Ui::ChatMessageBox, (Client::Ui::Rect{193, 422, 180, 14}));
    EXPECT_EQ(Client::Ui::ChatWhisperBox, (Client::Ui::Rect{376, 422, 50, 14}));
}

// The split: every state of the log and the input, at both sizes, drawn from its view by the ported drawing (the ports'
// way, which a document takes later) is what chat Task 1 recorded: the vertices, the hand-offs and what the draw wrote.
TEST_F(ChatViewsTest, TheSplitDrawsTheSameChat)
{
    const std::vector<Client::Tests::RecordedCase> recorded =
        Client::Tests::ReadRecordedCases(DataOf("chat", "quads.txt"));
    std::vector<std::string> handOffs;
    for (const std::string& line : Client::Tests::ReadLines(DataOf("chat", "handoff.txt")))
        handOffs.push_back(line);
    std::map<std::string, std::string> afters;
    for (const std::string& line : Client::Tests::ReadLines(DataOf("chat", "after.txt")))
        afters.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    std::size_t at = 0;
    for (const ChatState& state : Client::Tests::ChatStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::ChatScreens)
        {
            ASSERT_LT(at, recorded.size());
            const std::string name = std::format("{} {}x{}", state.name, screen.width, screen.height);
            SCOPED_TRACE(name);
            Shown shown;
            const DrawnChat drawn = Client::Tests::DrawnChatState(
                state, screen, m_data, [&shown](Client::Tests::ChatScene& scene) { InstallThePorts(scene, shown); });
            EXPECT_EQ(recorded[at].name, state.name);
            Client::Tests::ExpectTheSameVertices(drawn.drawn.vertices, recorded[at].vertices);
            EXPECT_EQ(drawn.drawn.handOff, recorded[at].handOff);
            const auto after = afters.find(name);
            ASSERT_NE(after, afters.end());
            EXPECT_EQ(std::format("{} {}", name, drawn.after), after->second);
            ++at;
        }
    }
    EXPECT_EQ(at, recorded.size());
}

// The scene: a chat opened with Enter reads the original's boxes until its input is drawn, and the document's after.
class ChatViewsSceneTest : public Client::Tests::ChatScriptScene
{
protected:
    static constexpr Client::Ui::Rect MovedMessage{250, 380, 120, 14};
    static constexpr Client::Ui::Rect MovedWhisper{380, 380, 40, 14};

    void InstallDocuments()
    {
        Client::Chat::ChatPorts& ports = m_world->States().chat.ports;
        ports.place = [](const ChatViews&, Client::Chat::ChatLayer) -> std::optional<Client::Chat::ChatPlace>
        { return Client::Chat::ChatPlace{.log = {}, .message = MovedMessage, .whisper = MovedWhisper}; };
        ports.show = [](Client::Chat::ChatLayer, const ChatViews&) {};
    }

    Client::Ui::Rect MessageBox()
    {
        const Client::Ui::OldWindowBase& base = m_world->ChatInput().message.base;
        return {base.x, base.y, base.width, base.height};
    }
    Client::Ui::Rect WhisperBox()
    {
        const Client::Ui::OldWindowBase& base = m_world->ChatInput().whisper.base;
        return {base.x, base.y, base.width, base.height};
    }

    // Enter down and one frame: the step that opens or closes the field and the frame's draw.
    void EnterDown()
    {
        Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Enter});
        Run("enter");
    }
    // Enter up and one frame.
    void EnterUp()
    {
        Send({.kind = Client::Input::InputEvent::Kind::KeyUp, .key = Client::Input::Key::Enter});
        Run("release");
    }
};

// The step that opens the input reads the message field's original box (193, 422, 180 x 14): the document's layout is
// from an earlier opening, and a click in the same breath as Enter must not read it. From the input's first draw on,
// which is that same frame's, the next step reads the document's, and each new opening starts again from the
// original's.
TEST_F(ChatViewsSceneTest, AChatJustOpenedUsesTheOriginalBoxes)
{
    StartAfresh();
    InstallDocuments();
    EXPECT_FALSE(m_world->GameUi().chatOpen);
    // Enter opens the input in this frame's step (the original's boxes) and the frame draws it for the first time: its
    // place is the document's from here, which the next step reads.
    EnterDown();
    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EXPECT_EQ(MessageBox(), MovedMessage);
    EXPECT_EQ(WhisperBox(), MovedWhisper);
    EnterUp();
    EXPECT_EQ(MessageBox(), MovedMessage);
    Run("steady");
    EXPECT_EQ(MessageBox(), MovedMessage);
    // Enter on the empty field closes it; Enter opens it again, and the boxes are the document's from its first draw.
    EnterDown();
    ASSERT_FALSE(m_world->GameUi().chatOpen);
    EnterUp();
    EnterDown();
    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EXPECT_EQ(MessageBox(), MovedMessage);
}

// The click in Enter's own step lands on the original's whisper box, where the opening put it, though the document's is
// elsewhere: the click in the next step lands on the document's.
TEST_F(ChatViewsSceneTest, AClickInEntersOwnStepReadsTheOriginalBox)
{
    StartAfresh();
    InstallDocuments();
    MoveTo(Client::Ui::ChatWhisperBox.x + 25.0f, Client::Ui::ChatWhisperBox.y + 7.0f, Client::Render::Canvas::Hud);
    Send({.kind = Client::Input::InputEvent::Kind::KeyDown, .key = Client::Input::Key::Enter});
    Button(Client::Input::MouseButton::Left, true);
    Run("enter-and-click");
    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EXPECT_EQ(m_world->ChatInput().field, Client::Ui::WhisperField);
    EXPECT_EQ(m_world->ChatInput().focus, Client::Ui::ChatFocus::Whisper);
    EXPECT_EQ(WhisperBox(), MovedWhisper);
}

// The colour is the fill's, whether the document or the ported drawing draws (the brief's order at 22): white when the
// input is shown. Stage 21 (the Crywolf interface) also starts with white in this frame, so this guards the fill's
// write against the day the ported drawing, which used to hold it, is deleted; it cannot see a missing write today.
TEST_F(ChatViewsTest, TheInputIsShownInWhite)
{
    const auto states = Client::Tests::ChatStates();
    const auto state =
        std::ranges::find_if(states, [](const ChatState& one) { return one.piece == Client::Tests::ChatPiece::Input; });
    ASSERT_NE(state, states.end());
    std::optional<Client::Render::Color> shown;
    static_cast<void>(
        Client::Tests::DrawnChatState(*state, Client::Tests::ChatScreens[1], m_data,
                                      [&shown](Client::Tests::ChatScene& scene)
                                      {
                                          Client::Chat::ChatPorts& ports = scene.world.States().chat.ports;
                                          ports.show = [&scene, &shown](Client::Chat::ChatLayer layer, const ChatViews&)
                                          {
                                              if (layer == Client::Chat::ChatLayer::Log)
                                              {
                                                  scene.sprites.SetColor(Client::Render::Color{1.0f, 0.0f, 0.0f, 0.5f});
                                                  return;
                                              }
                                              const std::size_t before = scene.sprites.Vertices().size();
                                              scene.sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
                                              ASSERT_GT(scene.sprites.Vertices().size(), before);
                                              shown = scene.sprites.Vertices()[before].color;
                                          };
                                      }));
    ASSERT_TRUE(shown.has_value());
    EXPECT_EQ(*shown, (Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f}));
}

// Without documents (no ports) nothing moves the boxes.
TEST_F(ChatViewsSceneTest, WithoutPortsTheBoxesStayTheOriginals)
{
    StartAfresh();
    EnterDown();
    ASSERT_TRUE(m_world->GameUi().chatOpen);
    EnterUp();
    EXPECT_EQ(MessageBox(), Client::Ui::ChatMessageBox);
    EXPECT_EQ(WhisperBox(), Client::Ui::ChatWhisperBox);
    EXPECT_EQ(m_world->Hud().chatLogLayout, Client::Kernel::ChatLogLayout{});
}

// The layout the documents place is the one the step reads: a log moved by the document takes its arrow where the
// document put it.
TEST_F(ChatViewsSceneTest, TheLogLayoutIsWrittenFromThePlace)
{
    StartAfresh();
    Client::Kernel::ChatLogLayout moved;
    moved.upArrow.left += 30;
    m_world->States().chat.ports.place =
        [moved](const ChatViews&, Client::Chat::ChatLayer layer) -> std::optional<Client::Chat::ChatPlace>
    {
        if (layer != Client::Chat::ChatLayer::Log)
            return std::nullopt;
        return Client::Chat::ChatPlace{
            .log = moved, .message = Client::Ui::ChatMessageBox, .whisper = Client::Ui::ChatWhisperBox};
    };
    m_world->States().chat.ports.show = [](Client::Chat::ChatLayer, const ChatViews&) {};
    Run("frame");
    EXPECT_EQ(m_world->Hud().chatLogLayout, moved);
    m_world->States().chat.ports = {};
    Run("frame");
    EXPECT_EQ(m_world->Hud().chatLogLayout, Client::Kernel::ChatLogLayout{});
}
} // namespace
