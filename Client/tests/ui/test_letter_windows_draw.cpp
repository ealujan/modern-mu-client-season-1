#include "Ui/LetterWindowViews.h"
#include "Ui/LetterWindowsDraw.h"

#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Core/PixelSize.h"
#include "Core/TextCodec.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"
#include "Render/PackedColor.h"
#include "Ui/ChatInput.h"
#include "Ui/FriendModel.h"
#include "Ui/FriendWindows.h"
#include "Ui/LetterModel.h"
#include "Ui/LetterWindows.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "Audio/SoundId.h"
#include "support/OldWindowViews.h"
#include "support/RecordingTextDrawer.h"

#include <array>
#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

using Client::Render::PackedColor;

// The drawing of the chat with a friend and of a letter's windows (CL9 milestone 10; 06 § HUD y ventanas, "Las cartas
// y el chat con un amigo"): 0x493fc0 with its rows (0x45f9c0, 0x460550), the members and the invitees (0x47a810 with
// 0x461cd0) and their lines (0x491ba0). The chat sits at (100, 80), 250 × 170: the inner area at (105, 101) of 240 ×
// 144, the rows with the bottom edge at 229 and 128 high, the EDIT at (107, 233) and the invite button at (291, 231).
// The read window (0x499d60, with the body 0x464d90 and 0x465770) too, 370 × 182 with the portrait: the inner area of
// 360 × 156 and the body with the bottom edge at 237, of 240 × 120. The names and texts are made up.
namespace
{
using Client::Core::PixelSize;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::DrawCommand;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Render::TextureSlot;
using Client::Render::Text::FontKind;
using Client::Render::Text::ITextMeasure;
using Client::Render::Text::TextColors;
using Client::Render::Text::TextExtent;
using Client::Tests::RecordingTextDrawer;
using Client::Tests::TextMarkerSlot;
using Client::Ui::ChatFocus;
using Client::Ui::FriendSend;
using Client::Ui::OldChatPart;
using Client::Ui::OldPortraitPart;
using Client::Ui::OldWindow;
using Client::Ui::OldWindowDrawContext;
using Client::Ui::OldWindowDrawView;
using Client::Ui::OldWindowGlobals;
using Client::Ui::OldWindowManager;
using Client::Ui::OldWindowMeasure;
using Client::Ui::OldWindowStepView;
using Client::Ui::OldWindowTexts;
using Client::Ui::PortraitCallKind;

constexpr PixelSize Screen640{640, 480};
constexpr PackedColor Dim{0xffc8dce6u};
constexpr std::string_view Hero = "Heroico";
constexpr std::int32_t ChatX = 100;
constexpr std::int32_t ChatY = 80;

// RecordingTextDrawer's letter size, so that what is measured is what it draws.
class DrawerMeasure final : public ITextMeasure
{
public:
    [[nodiscard]] TextExtent Measure(FontKind /*font*/, std::string_view text) const override
    {
        return {static_cast<int>(Client::Core::LettersIn(text)) * RecordingTextDrawer::LetterWidth,
                RecordingTextDrawer::Height};
    }
};

// Each text is "t<index>", except the format of the read window's top row (1014) and the write window's labels (1000
// and 1005), of different widths.
std::string TextOf(std::size_t index)
{
    if (index == 1014)
        return "De %s el %s a las %s";
    if (index == 1000)
        return "Destinatario";
    if (index == 1005)
        return "Tema";
    return "t" + std::to_string(index);
}

// A room member: an aggregate and not a std::pair (C4244 with an int literal in a std::uint8_t).
struct NewMember
{
    std::string name;
    std::uint8_t index = 0;
};

// A chat row: who (0xff, nobody), the text and the kind.
struct NewLine
{
    std::uint8_t speaker = 0xff;
    std::string text;
    std::int32_t kind = 0;
};

// A view's text: what it says, where, in which font and colors.
void ExpectText(const Client::Ui::OldText& shown, std::string_view text, int left, int top, const TextColors& colors)
{
    SCOPED_TRACE(std::string(text));
    EXPECT_EQ(shown.text, text);
    EXPECT_EQ(shown.left, left);
    EXPECT_EQ(shown.top, top);
    EXPECT_EQ(shown.colors, colors);
    EXPECT_EQ(shown.font, FontKind::Normal);
}

class LetterWindowsDrawTest : public ::testing::Test
{
protected:
    LetterWindowsDrawTest() : m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
    }

    OldWindowGlobals Globals()
    {
        return OldWindowGlobals{.leftHeld = m_leftHeld,
                                .leftClick = m_leftClick,
                                .releasedClick = m_released,
                                .mouseOnUi = m_mouseOnUi,
                                .hovered = m_hovered,
                                .capture = m_capture,
                                .pressedButton = m_pressedButton,
                                .keyboardFocus = m_focus,
                                .sound = m_sound,
                                .focusedList = m_focusedList,
                                .wheel = m_wheel,
                                .rightClick = m_rightClick,
                                .doubleClick = m_doubleClick,
                                .mouseUpdateTime = &m_mouseUpdateTime,
                                .mouseUpdateTimeMax = &m_mouseUpdateTimeMax};
    }

    // The step with a test portrait that builds the character without drawing rand().
    OldWindowStepView StepView()
    {
        OldWindowStepView view{.mouseX = 639,
                               .mouseY = 479,
                               .keyEdge = [](std::uint8_t /*key*/) { return false; },
                               .keyDown = {},
                               .chatOpen = false,
                               .texts = &m_texts,
                               .measure = &m_measure,
                               .send = [](const FriendSend& /*send*/) {},
                               .whisperTo = {},
                               .openFriends = {}};
        view.portrait = [](OldPortraitPart& portrait, PortraitCallKind kind,
                           std::int32_t /*arg*/) -> Client::Core::Expected<void, std::string>
        {
            if (kind == PortraitCallKind::Build)
                portrait.built = 1;
            return {};
        };
        view.heroName = std::string(Hero);
        return view;
    }

    // 0x48ee60 with the 1 at (100, 80): the hero and the members (0x493c90) and the rows (0x493f80).
    OldWindow& OpenAChat(const std::vector<NewMember>& members, const std::vector<NewLine>& lines)
    {
        const OldWindowGlobals globals = Globals();
        const OldWindowStepView view = StepView();
        const auto opened = Client::Ui::CreateTheOldWindow(
            m_manager,
            Client::Ui::OldWindowRequest{
                .kind = Client::Ui::ChatCase, .x = ChatX, .y = ChatY, .data = "t994", .aux = 0, .flags = 0},
            m_texts, m_measure, &globals, &view);
        EXPECT_TRUE(opened.HasValue()) << opened.Error();
        m_chat = opened.HasValue() ? opened.Value() : 0;
        OldWindow& chat = Chat();
        EXPECT_TRUE(Client::Ui::AddAChatMember(m_manager, chat, Hero, 0, 0, Hero, &m_measure).HasValue());
        for (const NewMember& member : members)
            EXPECT_TRUE(
                Client::Ui::AddAChatMember(m_manager, chat, member.name, member.index, 0, Hero, &m_measure).HasValue());
        for (const NewLine& line : lines)
        {
            const auto added =
                Client::Ui::AddAChatLine(m_manager, chat, line.speaker, line.text, line.kind, 0, &m_measure);
            EXPECT_TRUE(added.HasValue()) << added.Error();
        }
        return chat;
    }

    OldWindow& Chat()
    {
        return m_manager.windows.at(m_chat);
    }

    // 0x48ee60 with the 6 at (100, 80) and the letter (0x499cb0) with its body.
    OldWindow& OpenALetter(std::string_view body)
    {
        const OldWindowGlobals globals = Globals();
        const OldWindowStepView view = StepView();
        const auto opened = Client::Ui::CreateTheOldWindow(
            m_manager,
            Client::Ui::OldWindowRequest{
                .kind = Client::Ui::LetterReadCase, .x = ChatX, .y = ChatY, .data = "t1054", .aux = 0, .flags = 0},
            m_texts, m_measure, &globals, &view);
        EXPECT_TRUE(opened.HasValue()) << opened.Error();
        m_letter = opened.HasValue() ? opened.Value() : 0;
        OldWindow& read = Letter();
        const auto set = Client::Ui::SetTheLetter(m_manager, read,
                                                  Client::Ui::LetterEntry{.selected = 0,
                                                                          .index = 3,
                                                                          .name = "Tordo",
                                                                          .subject = "Asado",
                                                                          .date = "2026/11/13",
                                                                          .time = "21:30",
                                                                          .type = 1},
                                                  body, &m_measure);
        EXPECT_TRUE(set.HasValue()) << set.Error();
        return read;
    }

    OldWindow& Letter()
    {
        return m_manager.windows.at(m_letter);
    }

    // 0x48ee60 with the 7 at (100, 80): the test portrait builds it and 0x497f50 leaves +0xb0 at 1.
    OldWindow& OpenAWrite()
    {
        const OldWindowGlobals globals = Globals();
        const OldWindowStepView view = StepView();
        const auto opened = Client::Ui::CreateTheOldWindow(
            m_manager,
            Client::Ui::OldWindowRequest{
                .kind = Client::Ui::LetterWriteCase, .x = ChatX, .y = ChatY, .data = "t1053", .aux = 0, .flags = 0},
            m_texts, m_measure, &globals, &view);
        EXPECT_TRUE(opened.HasValue()) << opened.Error();
        m_letter = opened.HasValue() ? opened.Value() : 0;
        return Letter();
    }

    // The windows' step, with the manager's queue.
    void Step()
    {
        const auto stepped = Client::Ui::StepTheOldWindows(m_manager, Globals(), StepView());
        ASSERT_TRUE(stepped.HasValue()) << stepped.Error();
    }

    OldWindowDrawContext Context()
    {
        return OldWindowDrawContext{.screen = m_sprites.Screen(),
                                    .measure = m_text,
                                    .dcFont = m_dcFont,
                                    .textColors = m_colors,
                                    .server = m_server};
    }

    // 0x490390 with the friends window open.
    Client::Core::Expected<void, std::string> Draw(std::int32_t x = 0, std::int32_t y = 0)
    {
        const OldWindowDrawView view{.mouseX = x,
                                     .mouseY = y,
                                     .leftClick = m_leftClick,
                                     .friendsOpen = true,
                                     .texts = &m_texts,
                                     .focusedList = m_focusedList,
                                     .focusedEdit = m_focusedEdit,
                                     .chatPlacement = m_placement,
                                     .portrait = m_portrait};
        m_walked = {};
        return Client::Tests::WalkTheViews(m_manager, Context(), view, m_walked);
    }

    // The title that the chat's frame shows, or "" without a chat.
    std::string ChatTitleShown() const
    {
        for (const Client::Ui::OldWindowView& view : m_walked.views)
        {
            if (std::holds_alternative<Client::Ui::ChatWindowView>(view.content))
                return view.frame.title.text;
        }
        return {};
    }

    const Client::Ui::ChatWindowView& ChatView() const
    {
        const auto* shown = m_walked.First<Client::Ui::ChatWindowView>();
        EXPECT_NE(shown, nullptr);
        static const Client::Ui::ChatWindowView none;
        return shown != nullptr ? *shown : none;
    }

    const Client::Ui::LetterReadView& ReadView() const
    {
        const auto* shown = m_walked.First<Client::Ui::LetterReadView>();
        EXPECT_NE(shown, nullptr);
        static const Client::Ui::LetterReadView none;
        return shown != nullptr ? *shown : none;
    }

    // 0x637680 alone: the window list's view.
    bool ListWalk()
    {
        m_walked = {};
        const auto walked =
            Client::Tests::WalkTheListView(m_manager, Context(), OldWindowDrawView{.texts = &m_texts}, m_walked);
        EXPECT_TRUE(walked.HasValue()) << (walked.HasValue() ? "" : walked.Error());
        return walked.HasValue();
    }

    const Client::Ui::WindowListView& ListView() const
    {
        const auto* shown = m_walked.First<Client::Ui::WindowListView>();
        EXPECT_NE(shown, nullptr);
        static const Client::Ui::WindowListView none;
        return shown != nullptr ? *shown : none;
    }

    const Client::Ui::LetterWriteView& WriteView() const
    {
        const auto* shown = m_walked.First<Client::Ui::LetterWriteView>();
        EXPECT_NE(shown, nullptr);
        static const Client::Ui::LetterWriteView none;
        return shown != nullptr ? *shown : none;
    }

    Client::Tests::WalkedViews m_walked;
    DrawerMeasure m_letters;
    OldWindowTexts m_texts{
        .notice = "Aviso", .question = "Pregunta", .yes = "Si", .no = "No", .lookup = TextOf, .recordLookup = TextOf};
    OldWindowMeasure m_measure{.measure = m_letters, .dcFont = FontKind::Normal, .screen = Screen640};
    OldWindowManager m_manager;
    SpriteBatch m_sprites;
    RecordingTextDrawer m_text;
    std::int32_t m_chat = 0;
    std::int32_t m_letter = 0;
    bool m_leftHeld = false;
    bool m_leftClick = false;
    bool m_released = false;
    std::uint8_t m_mouseOnUi = 0;
    std::int32_t m_hovered = 0;
    std::int32_t m_capture = 0;
    std::int32_t m_pressedButton = 0;
    ChatFocus m_focus = ChatFocus::Game;
    std::optional<Client::Audio::SoundId> m_sound;
    std::int32_t m_focusedList = 0;
    std::int32_t m_wheel = 0;
    bool m_rightClick = false;
    bool m_doubleClick = false;
    std::int32_t m_mouseUpdateTime = 0;
    std::int32_t m_mouseUpdateTimeMax = 6;
    std::int32_t m_focusedEdit = 0;
    std::int32_t m_placement = 0;
    // The portrait's vtable + 0x14 that the game gives; empty, the portrait in view stops.
    std::function<Client::Core::Expected<void, std::string>(OldPortraitPart&)> m_portrait;
    FontKind m_dcFont = FontKind::Bold;
    TextColors m_colors{};
    Client::Core::TextEncoding m_server = Client::Core::TextEncoding::Windows1252;
};

// With two members (the hero and a friend) and without the invite list: the rows' bar, the rows from bottom to top (the
// last at the bottom: the system one without a name and the friend's with theirs), the line of the 2 and the black
// below, the invite button and the EDIT. The numbers are those the ported quads were drawn at.
TEST_F(LetterWindowsDrawTest, TheChatFillsItsLinesItsBottomItsButtonAndItsEdit)
{
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {{1, "hola che", 3}, {0xff, "se sumo alguien", 1}});
    const OldChatPart& part = chat.chat;
    ASSERT_EQ(part.lines.base.x, 105);
    ASSERT_EQ(part.lines.base.y, 229);
    ASSERT_EQ(part.lines.base.width, 240);
    ASSERT_EQ(part.lines.base.height, 128);
    ASSERT_EQ(part.edit.base.x, 107);
    ASSERT_EQ(part.edit.base.y, 233);
    ASSERT_EQ(part.inviteButton.base.x, 291);
    ASSERT_EQ(part.inviteButton.base.y, 231);
    m_focusedEdit = part.edit.base.id;

    const auto drawn = Draw();
    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

    const Client::Ui::ChatWindowView& view = ChatView();
    // 0x45fac0: the arrows at (x + w - 12, y - h - 1) and (x + w - 12, y - 12), not pressed.
    EXPECT_EQ(view.linesFrame.left, 105);
    EXPECT_EQ(view.linesFrame.width, 240);
    EXPECT_EQ(view.linesFrame.top, 101);
    EXPECT_EQ(view.linesFrame.height, 128);
    EXPECT_FALSE(view.linesFrame.upPressed);
    EXPECT_FALSE(view.linesFrame.downPressed);
    // Two members: neither the members' list nor the invite list, nor the send button.
    EXPECT_FALSE(view.members.has_value());
    EXPECT_FALSE(view.invites.has_value());
    EXPECT_FALSE(view.membersSeparator.has_value());
    EXPECT_FALSE(view.invitesSeparator.has_value());
    EXPECT_FALSE(view.sendShown);
    // 0x4941ae..0x494281: the line of the 2 at (105, 144 + 101 - 16) of 240 x 1 and the 7 at (105, 230) of 240 x 15.
    EXPECT_FLOAT_EQ(view.bottom.left, 105.0f);
    EXPECT_FLOAT_EQ(view.bottom.width, 240.0f);
    EXPECT_FLOAT_EQ(view.bottom.lineTop, 229.0f);
    EXPECT_FLOAT_EQ(view.bottom.barTop, 230.0f);
    EXPECT_TRUE(view.inviteButton.shown);
    EXPECT_EQ(view.inviteButton.left, 291);
    EXPECT_EQ(view.inviteButton.top, 231);
    EXPECT_EQ(view.inviteButton.width, 53);
    EXPECT_EQ(view.inviteButton.height, 13);
    EXPECT_EQ(view.inviteButton.label, "t993");
    EXPECT_TRUE(view.field.shown);
    EXPECT_TRUE(view.field.focused);
    EXPECT_EQ(view.field.field, &part.edit);
    EXPECT_FLOAT_EQ(part.edit.caretHeight, 13.0f);

    // 0x460550: row 0 at y - 0x10 and row 1, 13 higher; the name at x + 8 with ": " and the text after its width (7
    // letters of 6); the system (1) in 0xff46a5d2, a member's name (3) in 0xffefdccd and their text in 0xffc8dce6, all
    // without background.
    ASSERT_EQ(view.lines.size(), 2u);
    EXPECT_EQ(view.lines[0].kind, "sistema");
    ExpectText(view.lines[0].text, "se sumo alguien", 113, 213,
               TextColors{.text = PackedColor{0xff46a5d2u}, .background = PackedColor{}});
    EXPECT_EQ(view.lines[1].kind, "miembro");
    ExpectText(view.lines[1].name, "Tordo: ", 113, 200,
               TextColors{.text = PackedColor{0xffefdccdu}, .background = PackedColor{}});
    ExpectText(view.lines[1].text, "hola che", 155, 200, TextColors{.text = Dim, .background = PackedColor{}});
    EXPECT_EQ(m_dcFont, FontKind::Normal);
}

// With the invite list (+0xb0 at 2, the 10 with 1 of 0x4944c0): the rows 0xa0 narrower, the members and the invitees
// with their bars and the chosen one's band, 0x491ba0's line at 0xa0 from the right edge and the 0x50 one, and the
// send-invitation button after the EDIT.
TEST_F(LetterWindowsDrawTest, TheInvitesFillTheMembersTheirSeparatorsAndTheSendButton)
{
    Client::Ui::AddAFriend(m_manager.friendModel, "Zorzal", 0, 3);
    Client::Ui::AddAFriend(m_manager.friendModel, "Calandria", 0, 1);
    OpenAChat({{"Tordo", 1}}, {});
    Client::Ui::PostToTheWindow(m_manager, m_chat, Client::Ui::CommandMessage, 1, 0);
    Step();
    const OldChatPart& part = Chat().chat;
    ASSERT_EQ(part.mode, 2);
    ASSERT_EQ(part.invitable.size(), 2u);
    // 0x4944c0 makes it 0x50 wider: the inner area, 320.
    ASSERT_EQ(Chat().base.width, 0x14a);
    ASSERT_EQ(part.lines.base.width, 160);
    ASSERT_EQ(part.users.base.x, 270);
    ASSERT_EQ(part.invite.base.x, 350);

    ASSERT_TRUE(Draw().HasValue());

    const Client::Ui::ChatWindowView& view = ChatView();
    ASSERT_TRUE(view.members.has_value());
    ASSERT_TRUE(view.invites.has_value());
    // 0x491ba0(105 + 320 - 0xa0, 101, 144 - 16): the line at x = 265, 0xa0 from the edge (the invitees' one, drawn
    // first), and the one at 0x50 from the edge, 345 (the members'), both 128 high.
    ASSERT_TRUE(view.invitesSeparator.has_value());
    EXPECT_FLOAT_EQ(view.invitesSeparator->left, 265.0f);
    EXPECT_FLOAT_EQ(view.invitesSeparator->top, 101.0f);
    EXPECT_FLOAT_EQ(view.invitesSeparator->height, 128.0f);
    ASSERT_TRUE(view.membersSeparator.has_value());
    EXPECT_FLOAT_EQ(view.membersSeparator->left, 345.0f);
    EXPECT_FLOAT_EQ(view.membersSeparator->height, 128.0f);
    // And the bottom line of the whole width.
    EXPECT_FLOAT_EQ(view.bottom.left, 105.0f);
    EXPECT_FLOAT_EQ(view.bottom.width, 320.0f);
    EXPECT_FLOAT_EQ(view.bottom.lineTop, 229.0f);
    // The send button at x + w - 0x4a, 0xe above the bottom edge.
    EXPECT_TRUE(view.sendShown);
    EXPECT_EQ(view.sendButton.left, 351);
    EXPECT_EQ(view.sendButton.top, 231);
    EXPECT_EQ(view.sendButton.width, 73);
    EXPECT_EQ(view.sendButton.height, 13);
    EXPECT_EQ(view.sendButton.label, "t993");
    EXPECT_EQ(view.inviteButton.label, "t996");
    // 0x461cd0: the members from x + 3, the deque's first at the bottom; without +0x130, without the location. The
    // last one in is first (0x460e70) and the deque's last, "Heroico", is the chosen one.
    ASSERT_EQ(view.members->rows.size(), 2u);
    EXPECT_EQ(view.members->rows[0].band.kind, "");
    ExpectText(view.members->rows[0].name, "Tordo", 273, 117, TextColors{.text = Dim, .background = PackedColor{}});
    EXPECT_EQ(view.members->rows[1].band.kind, "elegida-con-teclas");
    ExpectText(view.members->rows[1].name, "Heroico", 273, 104,
               TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{}});
    EXPECT_TRUE(view.members->rows[0].place.text.empty());
    ASSERT_EQ(view.invites->rows.size(), 2u);
    ExpectText(view.invites->rows[0].name, "Zorzal", 353, 117, TextColors{.text = Dim, .background = PackedColor{}});
    ExpectText(view.invites->rows[1].name, "Calandria", 353, 104,
               TextColors{.text = PackedColor{0xff000000u}, .background = PackedColor{}});
}

// With three members the rows get 0x50 narrower and the members show with the 0x50 line; without the invite list,
// neither it nor its line nor the send button.
TEST_F(LetterWindowsDrawTest, ThreeMembersShowTheMembersWithoutTheInvites)
{
    OpenAChat({{"Tordo", 1}, {"Zorzal", 2}}, {});
    ASSERT_EQ(Chat().chat.lines.base.width, 160);

    ASSERT_TRUE(Draw().HasValue());

    const Client::Ui::ChatWindowView& view = ChatView();
    ASSERT_TRUE(view.members.has_value());
    EXPECT_FALSE(view.invites.has_value());
    ASSERT_TRUE(view.membersSeparator.has_value());
    EXPECT_FLOAT_EQ(view.membersSeparator->left, 265.0f);
    EXPECT_FALSE(view.invitesSeparator.has_value());
    EXPECT_FALSE(view.sendShown);
    // 0x460e70 (0x4610c9..0x4610de) chooses the first on each add: the band of "Zorzal", the last one in.
    ASSERT_FALSE(view.members->rows.empty());
    EXPECT_EQ(Chat().chat.users.selection, 1);
    EXPECT_EQ(Chat().chat.members.front().name, "Zorzal");
}

// 0x460550: the name and text colors by the kind (+0x110), with no case for 6 or more (the previous ones stay); with
// 0x6c7a88 at 1, a text's black background stays at 0, and the name's does not.
TEST_F(LetterWindowsDrawTest, TheChatRowColorsGoByTheKind)
{
    OpenAChat({{"Tordo", 1}}, {{1, "a", 7}, {1, "b", 5}, {1, "c", 4}, {1, "d", 2}, {1, "e", 0}});
    m_colors = TextColors{.text = PackedColor{0xff123456u}, .background = PackedColor{0xff000000u}};
    m_placement = 1;

    ASSERT_TRUE(Draw().HasValue());

    const auto colors = [](std::uint32_t text, std::uint32_t background)
    { return TextColors{.text = PackedColor{text}, .background = PackedColor{background}}; };
    const auto& lines = ChatView().lines;
    ASSERT_GE(lines.size(), 4u);
    ExpectText(lines[0].name, "Tordo: ", 113, 213, colors(0xff000000u, 0x32c8ffu));
    ExpectText(lines[0].text, "e", 155, 213, colors(0xff000000u, 0x32c8ffu));
    ExpectText(lines[1].name, "Tordo: ", 113, 200, colors(0xff001effu, 0));
    ExpectText(lines[1].text, "d", 155, 200, colors(0xff001effu, 0));
    ExpectText(lines[2].name, "Tordo: ", 113, 187, colors(0xff000000u, 0xffc800u));
    ExpectText(lines[2].text, "c", 155, 187, colors(0xff000000u, 0xffc800u));
    ExpectText(lines[3].name, "Tordo: ", 113, 174, colors(0xff000000u, 0x96ff00u));
    ExpectText(lines[3].text, "b", 155, 174, colors(0xff000000u, 0x96ff00u));

    // The 7 first (the last row): its colors are whatever there are.
    m_colors = TextColors{.text = PackedColor{0xff123456u}, .background = PackedColor{0xff000000u}};
    // Only the first that arrived, which is the second deque's last.
    std::deque<Client::Ui::ChatLine>& wrapped = Chat().chat.wrappedRows;
    wrapped.erase(wrapped.begin(), wrapped.end() - 1);
    Chat().chat.lines.fixedCountValue = 1;
    ASSERT_TRUE(Draw().HasValue());
    ASSERT_EQ(ChatView().lines.size(), 1u);
    ExpectText(ChatView().lines[0].name, "Tordo: ", 113, 213, colors(0xff123456u, 0xff000000u));
    ExpectText(ChatView().lines[0].text, "a", 155, 213, colors(0xff123456u, 0));
}

// At 800 x 600 the name's width is ftol(cx / rx): 7 letters of 6 over 1.25.
TEST_F(LetterWindowsDrawTest, TheNameWidthIsIn640)
{
    OpenAChat({{"Tordo", 1}}, {{1, "hola", 3}});
    m_sprites.Begin(PixelSize{800, 600});

    ASSERT_TRUE(Draw().HasValue());

    ASSERT_EQ(ChatView().lines.size(), 1u);
    ExpectText(ChatView().lines[0].name, "Tordo: ", 113, 213,
               TextColors{.text = PackedColor{0xffefdccdu}, .background = PackedColor{}});
    ExpectText(ChatView().lines[0].text, "hola", 113 + 33, 213, TextColors{.text = Dim, .background = PackedColor{}});
}

// With more rows than fit and the list scrolled, the first one shown is the scroll's counting from the last
// (0x460130's deque has the last first).
TEST_F(LetterWindowsDrawTest, TheScrolledLinesStartFromTheLast)
{
    std::vector<NewLine> lines;
    for (char letter = 'a'; letter <= 'l'; ++letter)
        lines.push_back(NewLine{.speaker = 0xff, .text = std::string(1, letter), .kind = 1});
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, lines);
    const std::int32_t rows = chat.chat.lines.rows;
    ASSERT_LT(rows, 12);
    chat.chat.lines.scroll = 2;

    ASSERT_TRUE(Draw().HasValue());

    const auto& shown = ChatView().lines;
    ASSERT_GE(shown.size(), static_cast<std::size_t>(rows));
    EXPECT_EQ(shown[0].text.text, "j");
    EXPECT_EQ(shown[0].text.top, 213);
    EXPECT_EQ(shown[1].text.text, "i");
    EXPECT_EQ(shown[static_cast<std::size_t>(rows) - 1].text.text, std::string(1, static_cast<char>('j' - (rows - 1))));
}

// 0x45f6f0 -> 0x45fea0 -> 0x460130: with 20 bytes or more between the name and the text, the text splits at the rows'
// width minus 0x1e (240 - 30) with the indent ftol((cx of "Tordo" + 5) / rx) = 35 on the first: 29 letters of 6 and
// the rest. The first goes with the name and the second without it, ahead: the view puts the second below and the
// first, with "Tordo: " (42 wide, not 35), above.
TEST_F(LetterWindowsDrawTest, ALongChatLineIsWrappedWithTheIndentOfTheName)
{
    constexpr std::string_view Said = "el asado del domingo se hace en la casa de la abuela con todos";
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {{1, std::string(Said), 3}});
    const OldChatPart& part = chat.chat;
    ASSERT_EQ(part.lines.base.width, 240);
    ASSERT_EQ(part.wrappedRows.size(), 2u);
    EXPECT_EQ(part.wrappedRows[0],
              (Client::Ui::ChatLine{.name = "", .text = std::string(Said.substr(29)), .kind = 3, .extra = 0}));
    EXPECT_EQ(part.wrappedRows[1],
              (Client::Ui::ChatLine{.name = "Tordo", .text = std::string(Said.substr(0, 29)), .kind = 3, .extra = 0}));
    EXPECT_EQ(part.lines.fixedCountValue, 2);

    ASSERT_TRUE(Draw().HasValue());
    const auto& lines = ChatView().lines;
    ASSERT_EQ(lines.size(), 2u);
    ExpectText(lines[0].text, std::string(Said.substr(29)), 113, 213,
               TextColors{.text = Dim, .background = PackedColor{}});
    ExpectText(lines[1].name, "Tordo: ", 113, 200,
               TextColors{.text = PackedColor{0xffefdccdu}, .background = PackedColor{}});
    ExpectText(lines[1].text, std::string(Said.substr(0, 29)), 155, 200,
               TextColors{.text = Dim, .background = PackedColor{}});
}

// The indent is of the name as it is shown: "Ã©Ã©Ã" takes the five letters of "Tordo", not the three that its bytes
// spell in UTF-8.
TEST_F(LetterWindowsDrawTest, TheIndentIsOfTheNameAsItIsShown)
{
    constexpr std::string_view Said = "el asado del domingo se hace en la casa de la abuela con todos";
    const OldChatPart& part = OpenAChat({{"\xc3\xa9\xc3\xa9\xc3", 1}}, {{1, std::string(Said), 3}}).chat;
    ASSERT_EQ(part.wrappedRows.size(), 2u);
    EXPECT_EQ(part.wrappedRows[1].text, Said.substr(0, 29));
}

// At 800 × 600 (rx = 1.25) the indent is ftol(35 / 1.25) = 28 and 0x459c70 measures in 640: the first takes 38
// letters.
TEST_F(LetterWindowsDrawTest, TheWrappingMeasuresIn640)
{
    constexpr std::string_view Said = "el asado del domingo se hace en la casa de la abuela con todos";
    m_measure.screen = PixelSize{800, 600};
    const OldChatPart& part = OpenAChat({{"Tordo", 1}}, {{1, std::string(Said), 3}}).chat;
    ASSERT_EQ(part.wrappedRows.size(), 2u);
    EXPECT_EQ(part.wrappedRows[0].text, Said.substr(38));
    EXPECT_EQ(part.wrappedRows[1].text, Said.substr(0, 38));
}

// The third member (0x493c90) narrows the rows by 0x50 and sends them the 9 (0x479240), which first splits them again
// (0x45fea0, at 160 − 30): 16, 21, 21 and 4 letters, and then counts the rows with the height already measured.
TEST_F(LetterWindowsDrawTest, TheThirdMemberNarrowsTheLinesAndWrapsThemAgain)
{
    constexpr std::string_view Said = "el asado del domingo se hace en la casa de la abuela con todos";
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {{1, std::string(Said), 3}, {0xff, "listo", 1}});
    ASSERT_EQ(chat.chat.wrappedRows.size(), 3u);
    ASSERT_TRUE(Client::Ui::AddAChatMember(m_manager, chat, "Zorzal", 2, 0, Hero, &m_measure).HasValue());
    const OldChatPart& part = chat.chat;
    EXPECT_EQ(part.lines.base.width, 160);
    std::deque<std::string> texts;
    for (const Client::Ui::ChatLine& line : part.wrappedRows)
        texts.push_back(line.text);
    EXPECT_EQ(texts, (std::deque<std::string>{"listo", std::string(Said.substr(58)), std::string(Said.substr(37, 21)),
                                              std::string(Said.substr(16, 21)), std::string(Said.substr(0, 16))}));
    EXPECT_EQ(part.wrappedRows[4].name, "Tordo");
    EXPECT_EQ(part.wrappedRows[3].name, "");
    EXPECT_EQ(part.lines.fixedCountValue, 5);
}

// 0x460308: a text that does not fit in 10 rows makes the original read the extra one outside its stack buffer
// (Q-C1012); MuRet keeps the 10 and drops the extra one. 0x45f6f0 keeps up to 0x100 bytes, which with 3 members (the
// narrower list) do not fit.
TEST_F(LetterWindowsDrawTest, AChatLineInMoreThanTenRowsKeepsTen)
{
    OldWindow& chat = OpenAChat({{"Tordo", 1}, {"Zorzal", 2}}, {});
    std::string said;
    while (said.size() < 0x120)
        said += "la ronda de mate sigue en la plaza hasta tarde ";
    const auto added = Client::Ui::AddAChatLine(m_manager, chat, 1, said, 3, 0, &m_measure);
    ASSERT_TRUE(added.HasValue()) << added.Error();
    ASSERT_EQ(chat.chat.lineRows.size(), 1u);
    EXPECT_EQ(chat.chat.lineRows[0].text.size(), 0x100u);
    ASSERT_EQ(chat.chat.wrappedRows.size(), 10u);
    EXPECT_EQ(chat.chat.wrappedRows.back().name, "Tordo");
    EXPECT_EQ(chat.chat.lines.fixedCountValue, 10);
}

// Dragged (state at 4), the draw (0x493fc0, without the frame) places its children again with the 8 before drawing
// them; resizing (1), also the 9 to the three lists.
TEST_F(LetterWindowsDrawTest, TheDraggedChatPlacesItsChildrenBeforeTheDraw)
{
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {});
    chat.base.x += 10;
    chat.base.y += 20;
    chat.base.state = Client::Ui::DraggedWindow;

    const auto filled = Client::Ui::FillTheChatWindow(m_manager, chat, Context(), OldWindowDrawView{.texts = &m_texts});
    ASSERT_TRUE(filled.HasValue()) << filled.Error();

    const OldChatPart& part = chat.chat;
    EXPECT_EQ(part.lines.base.x, 115);
    EXPECT_EQ(part.lines.base.y, 249);
    EXPECT_EQ(part.users.base.x, 280);
    EXPECT_EQ(part.invite.base.y, 249);
    EXPECT_EQ(part.inviteButton.base.x, 301);
    EXPECT_EQ(part.sendButton.base.y, 251);
    EXPECT_EQ(part.edit.base.x, 117);
    // Not the 9: the rows' height stays.
    EXPECT_EQ(part.lines.base.height, 128);
    // The view has the places the game gave.
    EXPECT_EQ(filled.Value().inviteButton.left, 301);

    chat.base.height += 26;
    chat.base.state = Client::Ui::ResizedWindow;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(part.lines.base.height, 154);
    EXPECT_EQ(part.users.base.height, 154);
    EXPECT_EQ(part.invite.base.height, 154);
    EXPECT_EQ(part.lines.base.y, 275);
}

// The read window with three rows: the body from top to bottom (the first at the top: 0x465450 has them from last to
// first), at x + 10 and in 0xffc8dce6; the line beside the portrait (0x78 before the right edge), the buttons' one and
// its black up to it, the top line and black and the 1014 with the last row's colors; the five buttons. At the end of
// the frame, the vtable + 0x54 (0x49a1d0) stops in the portrait's draw without the game, after the window's view.
TEST_F(LetterWindowsDrawTest, TheReadWindowFillsItsBodyItsBarsAndItsButtonsUntilThePortrait)
{
    OldWindow& read = OpenALetter("linea uno\nlinea dos\nlinea tres");
    const Client::Ui::OldLetterPart& letter = read.letter;
    ASSERT_EQ(letter.portraitMode, 2);
    ASSERT_EQ(read.base.width, 370);
    ASSERT_EQ(letter.lines.base.x, 105);
    ASSERT_EQ(letter.lines.base.y, 237);
    ASSERT_EQ(letter.lines.base.width, 240);
    ASSERT_EQ(letter.lines.base.height, 120);
    ASSERT_EQ(letter.buttons[0].base.x, 107);
    ASSERT_EQ(letter.buttons[0].base.y, 241);

    const auto drawn = Draw();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x49a1d0"), std::string::npos);
    EXPECT_NE(drawn.Error().find("0x497c10"), std::string::npos);
    EXPECT_NE(drawn.Error().find("sin el juego"), std::string::npos);

    // The window's view reached the documents before the portrait stopped the walk.
    const Client::Ui::LetterReadView& view = ReadView();
    // 0x499e44..0x49a0f4: the side line at (105 + 360 - 0x78, 156 + 101 - 19), the buttons' one at y + h - 20 of
    // 360 - 120 and the black of 18 below; above, the line at y + 0xe and the black of 14.
    EXPECT_TRUE(view.portraitSide);
    EXPECT_FLOAT_EQ(view.portraitLineLeft, 345.0f);
    EXPECT_FLOAT_EQ(view.left, 105.0f);
    EXPECT_FLOAT_EQ(view.width, 360.0f);
    EXPECT_FLOAT_EQ(view.buttonsWidth, 240.0f);
    EXPECT_FLOAT_EQ(view.buttonsLineTop, 237.0f);
    EXPECT_FLOAT_EQ(view.buttonsBarTop, 238.0f);
    EXPECT_FLOAT_EQ(view.headerLineTop, 115.0f);
    EXPECT_FLOAT_EQ(view.headerTop, 101.0f);
    // The buttons in their order: +0x9e0, +0xa68, +0xaf0, +0xb78 and +0xc00.
    ASSERT_EQ(view.buttons.size(), 5u);
    const std::array<std::array<int, 4>, 5> places{
        {{107, 241, 50, 14}, {158, 241, 50, 14}, {291, 241, 50, 14}, {209, 241, 40, 14}, {250, 241, 40, 14}}};
    for (std::size_t at = 0; at < places.size(); ++at)
    {
        SCOPED_TRACE(at);
        EXPECT_EQ(view.buttons[at].left, places[at][0]);
        EXPECT_EQ(view.buttons[at].top, places[at][1]);
        EXPECT_EQ(view.buttons[at].width, places[at][2]);
        EXPECT_EQ(view.buttons[at].height, places[at][3]);
    }
    EXPECT_EQ(view.buttons[0].label, "t1010");
    EXPECT_EQ(view.buttons[0].labelLeft, 117);
    EXPECT_EQ(view.buttons[0].labelTop, 242);
    // 0x465710 (= 0x461c70): (3 - row) * 13 - 120 - 10 + 237.
    const TextColors dim{.text = Dim, .background = PackedColor{}};
    ASSERT_EQ(view.body.size(), 3u);
    ExpectText(view.body[0], "linea tres", 115, 146, dim);
    ExpectText(view.body[1], "linea dos", 115, 133, dim);
    ExpectText(view.body[2], "linea uno", 115, 120, dim);
    ExpectText(view.header, "De Tordo el 2026/11/13 a las 21:30", 108, 104, dim);
}

// With +0x774 below 2 (nobody sets it so in the original), the buttons' line and black span the whole width and the
// vtable + 0x54 draws nothing. Without rows, everything continues with the normal blend.
TEST_F(LetterWindowsDrawTest, WithoutThePortraitModeTheBarsAreWholeAndNothingIsCut)
{
    OldWindow& read = OpenALetter("");
    read.letter.portraitMode = 1;

    ASSERT_TRUE(Draw().HasValue());

    const Client::Ui::LetterReadView& view = ReadView();
    EXPECT_FALSE(view.portraitSide);
    EXPECT_FLOAT_EQ(view.buttonsWidth, 360.0f);
    EXPECT_FLOAT_EQ(view.buttonsLineTop, 237.0f);
    EXPECT_FLOAT_EQ(view.buttonsBarTop, 238.0f);
    EXPECT_FALSE(view.portrait.shown);
    EXPECT_EQ(Client::Ui::DrawTheLetterPortrait(read, OldWindowDrawView{}).HasValue(), true);
}

// With the game, both windows' vtable + 0x54 pass their portrait (+0xb0 the read one, +0xb4 the write one) to the
// vtable + 0x14 (0x497c10) at the end of the frame, after the window's view is shown and before the next window's, and
// its error is the walk's.
TEST_F(LetterWindowsDrawTest, WithTheGameBothLetterWindowsDrawTheirPortraitLast)
{
    OldWindow& read = OpenALetter("hola");
    std::vector<OldPortraitPart*> drawnParts;
    std::size_t viewsBefore = 0;
    m_portrait = [&](OldPortraitPart& part) -> Client::Core::Expected<void, std::string>
    {
        drawnParts.push_back(&part);
        viewsBefore = m_walked.views.size();
        return {};
    };
    ASSERT_TRUE(Draw().HasValue());
    ASSERT_EQ(drawnParts.size(), 1u);
    EXPECT_EQ(drawnParts[0], &read.letter.portrait);
    // The letter's view was shown, and the window list's came after the portrait.
    EXPECT_EQ(viewsBefore, 1u);
    ASSERT_EQ(m_walked.views.size(), 2u);
    EXPECT_EQ(m_walked.views[0].kind, Client::Ui::OldWindowKind::LetterReadWindow);
    EXPECT_EQ(m_walked.views[1].kind, Client::Ui::OldWindowKind::WindowList);

    OldWindow& write = OpenAWrite();
    drawnParts.clear();
    m_portrait = [&](OldPortraitPart& part) -> Client::Core::Expected<void, std::string>
    {
        drawnParts.push_back(&part);
        return Client::Core::Unexpected(std::string("el modelo"));
    };
    const auto drawn = Draw();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_EQ(drawn.Error(), "el modelo");
    ASSERT_EQ(drawnParts.size(), 1u);
    EXPECT_TRUE(drawnParts[0] == &read.letter.portrait || drawnParts[0] == &write.letter.portrait);
}

// Dragged and resizing, 0x499d60 places the list, the buttons and the portrait again (the 8) and measures the list and
// the portrait again (the 9).
TEST_F(LetterWindowsDrawTest, TheDraggedReadWindowPlacesItsChildren)
{
    OldWindow& read = OpenALetter("hola");
    read.base.x += 10;
    read.base.height += 13;
    read.base.state = Client::Ui::ResizedWindow;

    const auto filled = Client::Ui::FillTheReadWindow(m_manager, read, Context(), OldWindowDrawView{.texts = &m_texts});
    ASSERT_TRUE(filled.HasValue()) << filled.Error();

    const Client::Ui::OldLetterPart& letter = read.letter;
    EXPECT_EQ(letter.lines.base.x, 115);
    EXPECT_EQ(letter.lines.base.y, 250);
    EXPECT_EQ(letter.lines.base.height, 133);
    EXPECT_EQ(letter.buttons[4].base.x, 260);
    EXPECT_EQ(letter.buttons[4].base.y, 254);
    // The portrait: 0x77 from the right edge, 0xf down, and 0xf shorter than the inner area.
    EXPECT_EQ(letter.portrait.base.x, 115 + 360 - 0x77);
    EXPECT_EQ(letter.portrait.base.height, 169 - 0xf);
    // The view has the places the game gave.
    EXPECT_EQ(filled.Value().buttons[4].left, 260);
    EXPECT_EQ(filled.Value().portrait.left, 115 + 360 - 0x77);
}

// The write window with the portrait (+0xb0 at 1): above, the black of 29 with the lines at y + 0xe and y + 0x1d,
// below the black of 19 and its line; the 1000 and the 1005 right-aligned in the 1000's width, in 0xffc8dce6 with the
// background there was; the three EDITs and the four buttons. At the end of the frame, the vtable + 0x54 (0x498800)
// stops in the portrait's draw without the game.
TEST_F(LetterWindowsDrawTest, TheWriteWindowFillsItsBarsItsLabelsItsEditsAndItsButtonsUntilThePortrait)
{
    OldWindow& write = OpenAWrite();
    const Client::Ui::OldLetterPart& letter = write.letter;
    ASSERT_EQ(letter.withPortrait, 1);
    ASSERT_EQ(write.base.width, 370);
    ASSERT_EQ(write.base.height, 216);
    ASSERT_EQ(letter.buttons.size(), 4u);
    m_colors = TextColors{.text = PackedColor{0xff123456u}, .background = PackedColor{0x00abcdefu}};

    const auto drawn = Draw();
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x498800"), std::string::npos);
    EXPECT_NE(drawn.Error().find("0x497c10"), std::string::npos);
    EXPECT_NE(drawn.Error().find("sin el juego"), std::string::npos);

    const Client::Ui::LetterWriteView& view = WriteView();
    // The inner area: (105, 101), 360 x 190.
    EXPECT_FLOAT_EQ(view.left, 105.0f);
    EXPECT_FLOAT_EQ(view.width, 360.0f);
    EXPECT_FLOAT_EQ(view.headerTop, 101.0f);
    EXPECT_FLOAT_EQ(view.headerLine1Top, 115.0f);
    EXPECT_FLOAT_EQ(view.headerLine2Top, 130.0f);
    EXPECT_FLOAT_EQ(view.bottomTop, 272.0f);
    // The buttons in their order: +0xa44, +0xacc, +0xb54 and +0xbdc, at x + 0xc, 0x3f, 0xfa and 0x12d of the inner area
    // and 0x10 above its bottom edge.
    ASSERT_EQ(view.buttons.size(), 4u);
    const std::array<int, 4> lefts{117, 168, 355, 406};
    for (std::size_t at = 0; at < lefts.size(); ++at)
    {
        SCOPED_TRACE(at);
        EXPECT_EQ(view.buttons[at].left, lefts[at]);
        EXPECT_EQ(view.buttons[at].top, 275);
        EXPECT_EQ(view.buttons[at].width, 50);
        EXPECT_EQ(view.buttons[at].height, 14);
    }
    EXPECT_TRUE(view.to.shown);
    EXPECT_TRUE(view.subject.shown);
    EXPECT_TRUE(view.body.shown);
    EXPECT_TRUE(view.body.bar.has_value());
    EXPECT_FALSE(view.to.bar.has_value());

    // 0x467060 with mode 3: the box is the 1000's (12 letters), and the 1005 starts 8 letters before its column 0.
    const TextColors labels{.text = Dim, .background = PackedColor{0x00abcdefu}};
    ExpectText(view.toLabel.text, "Destinatario", 108, 104, labels);
    EXPECT_TRUE(view.toLabel.drawn);
    EXPECT_EQ(view.toLabel.firstColumn, 0);
    EXPECT_EQ(view.toLabel.width, 72);
    ExpectText(view.subjectLabel.text, "Tema", 108, 119, labels);
    EXPECT_TRUE(view.subjectLabel.drawn);
    EXPECT_EQ(view.subjectLabel.firstColumn, 24 - 72);
    EXPECT_EQ(view.subjectLabel.width, 72);
}

// Without the portrait (+0xb0 at 0), the buttons +0xb54 and +0xbdc are not drawn and the vtable + 0x54 draws nothing.
TEST_F(LetterWindowsDrawTest, WithoutThePortraitTheWriteWindowFillsTwoButtons)
{
    OldWindow& write = OpenAWrite();
    write.letter.withPortrait = 0;

    ASSERT_TRUE(Draw().HasValue());

    const Client::Ui::LetterWriteView& view = WriteView();
    EXPECT_EQ(view.buttons.size(), 2u);
    EXPECT_FALSE(view.portrait.shown);
}

TEST_F(LetterWindowsDrawTest, TheWriteWindowEditsShowTheirTextAndTheFocusedCaret)
{
    OldWindow& write = OpenAWrite();
    Client::Ui::OldLetterPart& letter = write.letter;
    letter.to.text.SetText("Tordo");
    letter.subject.text.SetText("Asado");
    letter.text.text.SetText("Hay asado");
    m_focusedEdit = letter.subject.base.id;

    static_cast<void>(Draw());

    // Each EDIT's text, and the focus on the subject's only; the caret at the end of the subject's text is the last
    // column (the bitmap's clip leaves it out: test_season1_edit).
    const Client::Ui::LetterWriteView& view = WriteView();
    EXPECT_EQ(view.to.edit.text, "Tordo");
    EXPECT_EQ(view.subject.edit.text, "Asado");
    EXPECT_EQ(view.body.edit.text, "Hay asado");
    EXPECT_FALSE(view.to.focused);
    EXPECT_TRUE(view.subject.focused);
    EXPECT_FALSE(view.body.focused);
    EXPECT_EQ(view.to.edit.caretColumn, -1);
    EXPECT_EQ(view.subject.edit.caretColumn, 5);
    EXPECT_EQ(view.to.field, &letter.to);
    EXPECT_EQ(view.subject.field, &letter.subject);
    EXPECT_EQ(view.body.field, &letter.text);
    EXPECT_EQ(letter.subject.draws, 1);
    EXPECT_EQ(letter.to.draws, 1);

    // With the caret in the middle, the column after the width of "As" shows it.
    letter.subject.text.SetCursor(2);
    letter.subject.draws = 0;
    static_cast<void>(Draw());

    EXPECT_EQ(WriteView().subject.edit.caretColumn, 2);
    EXPECT_EQ(WriteView().subject.edit.selectionStart, WriteView().subject.edit.selectionEnd);
}

// Dragged and resizing, 0x498480 places the buttons, the EDITs and the portrait again (the 8), but does not measure
// them (does not send the 9): the body EDIT keeps its height.
TEST_F(LetterWindowsDrawTest, TheDraggedWriteWindowPlacesItsChildrenWithoutSizingThem)
{
    OldWindow& write = OpenAWrite();
    const Client::Ui::OldLetterPart& letter = write.letter;
    const std::int32_t toX = letter.to.base.x;
    const std::int32_t bodyHeight = letter.text.base.height;
    const std::int32_t portraitHeight = letter.portrait.base.height;
    write.base.x += 10;
    write.base.y += 20;
    write.base.height += 13;
    write.base.state = Client::Ui::ResizedWindow;

    const auto filled =
        Client::Ui::FillTheWriteWindow(m_manager, write, Context(), OldWindowDrawView{.texts = &m_texts});
    ASSERT_TRUE(filled.HasValue()) << filled.Error();

    EXPECT_EQ(letter.to.base.x, toX + 10);
    EXPECT_EQ(letter.subject.base.y, 80 + 20 + 0x15 + 0x12);
    EXPECT_EQ(letter.text.base.y, 80 + 20 + 0x15 + 0x21);
    EXPECT_EQ(letter.text.base.height, bodyHeight);
    // The buttons, at 0x10 from the inner area's bottom edge, which went 13 lower.
    EXPECT_EQ(letter.buttons[0].base.x, 127);
    EXPECT_EQ(letter.buttons[0].base.y, 275 + 20 + 13);
    EXPECT_EQ(letter.buttons[3].base.x, 416);
    EXPECT_EQ(letter.portrait.base.x, 115 + 360 - 0x77);
    EXPECT_EQ(letter.portrait.base.height, portraitHeight);
    // The view has the places the game gave.
    EXPECT_EQ(filled.Value().buttons[0].left, 127);
    EXPECT_EQ(filled.Value().buttons[0].top, 275 + 20 + 13);
}

// F5 with three chats: the first waits for a message, the second (with three members) is the chosen one and the third
// is minimized. 0x4a5490: the background of the 3 and the border of the 15 with the blink, 17 * 2 above the bottom
// edge (0x1b3); 0x4a5750, from bottom to top: the band of the 0x11 or the 0x10, the title's friend in black with the
// blink's alpha and, with more than two members, the win_mark.tga mark.
TEST_F(LetterWindowsDrawTest, TheWindowListFillsTheChatsWithTheirBandsAndTheirMarks)
{
    const std::int32_t first = OpenAChat({{"Tordo", 1}}, {}).base.id;
    const std::int32_t second = OpenAChat({{"Zorzal", 1}, {"Mirlo", 2}}, {}).base.id;
    OldWindow& third = OpenAChat({{"Hornero", 1}}, {});
    third.base.state = Client::Ui::MinimizedWindow;
    OldWindow& list = m_manager.windowList;
    ASSERT_EQ(list.list.chats.size(), 3u);
    ASSERT_EQ(list.list.chats[0], first);
    ASSERT_EQ(list.list.chats[1], second);
    list.base.state = Client::Ui::ShownWindow;
    list.list.blink = 1.0f;
    list.list.cursor = 1;
    list.list.waiting.push_back(first);

    ASSERT_TRUE(ListWalk());

    const Client::Ui::WindowListView& view = ListView();
    EXPECT_TRUE(view.chatsShown);
    EXPECT_FLOAT_EQ(view.blink, 1.0f);
    EXPECT_FLOAT_EQ(view.rowHeight, 13.0f);
    // The row measures 13 ("0"), and with the margin 17: 34 high from 0x1b3 - 34, at x = 0x246, 0x34 wide.
    EXPECT_FLOAT_EQ(view.left, 582.0f);
    EXPECT_FLOAT_EQ(view.top, 401.0f);
    EXPECT_FLOAT_EQ(view.width, 52.0f);
    EXPECT_FLOAT_EQ(view.height, 34.0f);
    EXPECT_FLOAT_EQ(view.rightEdgeLeft, 633.0f);
    EXPECT_FLOAT_EQ(view.bottomEdgeTop, 435.0f);
    // The band: x + 1, 1 lower than the row, of w - 2 x (13 + 3); the waiting chat's is the 0x11 (kind "en-espera"),
    // the chosen one's the 0x10 ("elegida").
    ASSERT_EQ(view.rows.size(), 2u);
    EXPECT_EQ(view.rows[0].kind, "en-espera");
    EXPECT_EQ(view.rows[0].paletteIndex, 0x11);
    EXPECT_FLOAT_EQ(view.rows[0].bandLeft, 583.0f);
    EXPECT_FLOAT_EQ(view.rows[0].bandTop, 419.0f);
    EXPECT_FLOAT_EQ(view.rows[0].bandWidth, 50.0f);
    EXPECT_FLOAT_EQ(view.rows[0].bandHeight, 16.0f);
    EXPECT_FALSE(view.rows[0].marked);
    EXPECT_EQ(view.rows[1].kind, "elegida");
    EXPECT_EQ(view.rows[1].paletteIndex, 0x10);
    EXPECT_FLOAT_EQ(view.rows[1].bandTop, 402.0f);
    // The mark, 4 x 6 at x + w - 7 and 5 lower than the row, for the chat of more than two members.
    EXPECT_TRUE(view.rows[1].marked);
    EXPECT_FLOAT_EQ(view.rows[1].markLeft, 627.0f);
    EXPECT_FLOAT_EQ(view.rows[1].markTop, 406.0f);
    // strtok(",") of the title: "t994" and the friends from back to front (0x460e70 adds them at the front: the first
    // one in, Zorzal); what follows the 994, at x + 2 and 3 lower.
    const TextColors black{.text = PackedColor{0xff000000u}, .background = PackedColor{}};
    ExpectText(view.rows[0].text, "Tordo", 584, 421, black);
    ExpectText(view.rows[1].text, "Zorzal", 584, 404, black);
}

// The texts' language can change with a chat open: its frame and its row in the window list have today's 994 and 995,
// not those of when it was closed.
TEST_F(LetterWindowsDrawTest, AClosedChatShowsItsTitleInTodaysLanguage)
{
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {});
    Client::Ui::CloseTheChat(chat, 1);
    ASSERT_TRUE(Draw().HasValue());
    ASSERT_EQ(ChatTitleShown(), "t995t994Tordo");
    m_texts.lookup = [](std::size_t index)
    {
        return index == Client::Ui::ChatClosedText  ? std::string("[cerrado] ")
               : index == Client::Ui::ChatTitleText ? std::string("Con ")
                                                    : TextOf(index);
    };

    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(ChatTitleShown(), "[cerrado] Con Tordo");
    m_manager.windowList.base.state = Client::Ui::ShownWindow;
    ASSERT_TRUE(ListWalk());
    ASSERT_EQ(ListView().rows.size(), 1u);
    EXPECT_EQ(ListView().rows[0].text.text, "Tordo");

    Client::Ui::CloseTheChat(chat, 0);
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(ChatTitleShown(), "Con Tordo");
}

// The members' names are the server's bytes, and the frame and the window list read them with its encoding.
TEST_F(LetterWindowsDrawTest, AChatWithAnAccentedNameShowsItInTheServersEncoding)
{
    OpenAChat({{"\xc8\xe2\xe0\xed", 1}}, {});
    m_server = Client::Core::TextEncoding::Windows1251;

    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(ChatTitleShown(), "t994Иван");
    m_manager.windowList.base.state = Client::Ui::ShownWindow;
    ASSERT_TRUE(ListWalk());
    ASSERT_EQ(ListView().rows.size(), 1u);
    EXPECT_EQ(ListView().rows[0].text.text, "Иван");
}

// Without a chosen or waiting one, the text in 0xc8dce6 with the blink's alpha (ftol(0.5 * 255)); a closed chat (the
// 995 in front) shows the friend the same, and one without friends in the title, the 995.
TEST_F(LetterWindowsDrawTest, TheWindowListShowsTheClosedChatsAndTheEmptyOnes)
{
    OldWindow& closed = OpenAChat({{"Tordo", 1}}, {});
    Client::Ui::CloseTheChat(closed, 1);
    ASSERT_EQ(closed.chat.title, (Client::Ui::ChatTitle{.names = "Tordo", .closed = true}));
    OpenAChat({}, {});
    OldWindow& list = m_manager.windowList;
    list.base.state = Client::Ui::ShownWindow;
    list.list.blink = 0.5f;
    list.list.cursor = list.list.chats.size();

    ASSERT_TRUE(ListWalk());

    const TextColors faded{.text = PackedColor{0x7fc8dce6u}, .background = PackedColor{}};
    ASSERT_EQ(ListView().rows.size(), 2u);
    ExpectText(ListView().rows[0].text, "Tordo", 584, 421, faded);
    ExpectText(ListView().rows[1].text, "t995", 584, 404, faded);
    // The background and the border go with the blink's alpha.
    EXPECT_FLOAT_EQ(ListView().blink, 0.5f);
}

// Hidden, or with every chat minimized, the list has nothing beyond the frame's.
TEST_F(LetterWindowsDrawTest, TheWindowListWithoutChatsToShowFillsNothing)
{
    OldWindow& chat = OpenAChat({{"Tordo", 1}}, {});
    OldWindow& list = m_manager.windowList;
    ASSERT_TRUE(ListWalk());
    EXPECT_FALSE(ListView().chatsShown);
    EXPECT_TRUE(ListView().rows.empty());

    list.base.state = Client::Ui::ShownWindow;
    chat.base.state = Client::Ui::MinimizedWindow;
    ASSERT_TRUE(ListWalk());
    EXPECT_FALSE(ListView().chatsShown);
    EXPECT_TRUE(ListView().rows.empty());
}
// 0x4a5120 without the friends window: with a waiting chat, a new letter and an unread one, the man (lit) and the
// letter, both in the first 12 fills of every 24 (the man's place and size are the document's). The new letter blinks
// at the 11 of every 24: the sixth blink (fill 131) turns it off; then the letter stays steady while there is an unread
// one. No rand().
TEST_F(LetterWindowsDrawTest, TheBarIconsBlinkTheWaitingChatAndTheNewLetterUntilTheSixthBlink)
{
    Client::Ui::OldWindowListPart& list = m_manager.windowList.list;
    list.waiting.push_back(7);
    list.newLetter = 1;
    Client::Ui::AddALetter(m_manager.letterModel, 3, "Tordo", "Asado", "2026/11/13", "21:30", 0);

    Client::Ui::FriendIconsView icons = Client::Ui::FillTheFriendIcons(m_manager);

    // The window list's place: 0x246 and 0x1b3, 0x34 x 0x12.
    EXPECT_EQ(icons.left, 582);
    EXPECT_EQ(icons.top, 435);
    EXPECT_EQ(icons.width, 52);
    EXPECT_EQ(icons.height, 18);
    EXPECT_FALSE(icons.friendsOpen);
    EXPECT_TRUE(icons.manLit);
    EXPECT_TRUE(icons.letterShown);
    EXPECT_EQ(list.barBlink, 1);
    EXPECT_EQ(list.letterBlinks, 0);

    // Fills 1..130: five blinks (at 11, 35, 59, 83 and 107), and the new letter stays.
    for (int draw = 1; draw < 131; ++draw)
        icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_EQ(list.barBlink, 131);
    EXPECT_EQ(list.letterBlinks, 5);
    EXPECT_EQ(list.newLetter, 1);
    // The 131 (131 % 24 = 11): the sixth turns it off and goes back to 0.
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_EQ(list.barBlink, 132);
    EXPECT_EQ(list.letterBlinks, 0);
    EXPECT_EQ(list.newLetter, 0);

    // Off (the 12 of every 24): without the man, and the letter steady for the unread one.
    list.barBlink = 12;
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_FALSE(icons.manLit);
    EXPECT_TRUE(icons.letterShown);
    EXPECT_EQ(list.barBlink, 13);

    // Read, nothing; with the new letter and off, neither.
    m_manager.letterModel.letters.front().type = 1;
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_FALSE(icons.letterShown);
    list.newLetter = 1;
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_FALSE(icons.manLit);
    EXPECT_FALSE(icons.letterShown);
    EXPECT_EQ(list.barBlink, 15);
    EXPECT_EQ(list.newLetter, 1);
    EXPECT_EQ(list.letterBlinks, 0);
}

// 0x4a5120 with the friends window open: the pressed button under the icons (the view says the friends window is open),
// the man and the letter. With none unread, the new letter turns off (0x4a6420(0)) and the letter is shown anyway in
// that fill; in the next, only with an unread one.
TEST_F(LetterWindowsDrawTest, WithTheFriendsWindowTheBarIconsGoOverThePushedButton)
{
    const auto opened = Client::Ui::OpenTheFriendsWindow(m_manager, Client::Ui::FriendsWindowX,
                                                         Client::Ui::FriendsWindowY, Globals(), StepView());
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    Client::Ui::OldWindowListPart& list = m_manager.windowList.list;
    list.waiting.push_back(7);
    list.newLetter = 1;

    Client::Ui::FriendIconsView icons = Client::Ui::FillTheFriendIcons(m_manager);

    EXPECT_TRUE(icons.friendsOpen);
    EXPECT_EQ(icons.left, 582);
    EXPECT_EQ(icons.top, 435);
    EXPECT_EQ(icons.width, 52);
    EXPECT_EQ(icons.height, 18);
    EXPECT_TRUE(icons.manLit);
    EXPECT_TRUE(icons.letterShown);
    EXPECT_EQ(list.newLetter, 0);
    EXPECT_EQ(list.barBlink, 1);

    // Without a new letter: with none unread, only the button and the man; with one, also the letter.
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_TRUE(icons.friendsOpen);
    EXPECT_TRUE(icons.manLit);
    EXPECT_FALSE(icons.letterShown);
    Client::Ui::AddALetter(m_manager.letterModel, 4, "Zorzal", "Mate", "2026/11/13", "22:00", 0);
    list.barBlink = 23;
    icons = Client::Ui::FillTheFriendIcons(m_manager);
    EXPECT_TRUE(icons.friendsOpen);
    EXPECT_FALSE(icons.manLit);
    EXPECT_TRUE(icons.letterShown);
    EXPECT_EQ(list.barBlink, 24);
}
} // namespace
