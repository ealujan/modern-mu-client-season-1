#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Messenger/GameFriends.h"
#include "Render/CanvasTransform.h"
#include "Tables/TextTable.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/FriendModel.h"
#include "Ui/FriendWindows.h"
#include "Ui/GameUiState.h"
#include "Ui/LetterModel.h"
#include "Ui/LetterWindows.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindows.h"
#include "Ui/PanelRegistry.h"
#include "support/FriendScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/RecordedBytes.h"

#include <stdexcept>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <bit>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The old windows in a game scene (social Task 7): the presses on the friends window, the add-a-friend box, the boxes,
// the chats, the letters and the window list, and the packets they send, as the ported controls did them.
namespace
{
using Client::Input::Key;
using Client::Render::Canvas;
using Client::Tests::Gesture;
using Client::Tests::ScenePress;

std::filesystem::path FriendsData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "friends" / name;
}

constexpr std::string_view PressesHeader =
    "social Task 7, Step 1: each frame of the presses on the old windows (test_friend_scenes.cpp's stretches) at\n"
    "1920 x 1080 (the Hud canvas), recorded with the ported windows at 0d2971ba: the state after the step, the rand()\n"
    "after the draw with the texts it drew, the packets the GameServer got, and the probe. The stretches from add-ok "
    "on\n"
    "were recorded in fix round 1 on a scratch tree whose Client/src is 0d2971ba's; the chat-room stretch's lines add "
    "what\n"
    "the chat server's connections were given (C1 10 00 on joining, C1 04, C1 03 01). Not recorded: the letters (no "
    "models\n"
    "in the scene, P-C212) and what the chat server sends back.\n"
    "social Task 8: the texts= column only was re-recorded once the window list's document drew its own texts: frames "
    "118\n"
    "and 119 lose six \"*Offline*\" texts from the text drawer's list. They are the window list's rows, whose text "
    "alpha\n"
    "follows the blink (0.25 and 0.5 in those frames), below the 0x80 threshold of the coded-letter decoder, which "
    "skips\n"
    "them; from 0.75 on they appear in both recordings. With the field cut out, every line is the one recorded at\n"
    "0d2971ba. The same for the three letter-row frames and the windows-header move frame (the letters' dates and "
    "times\n"
    "are drawn by the friends window's document, not through the text drawer): one token each.\n"
    "chat Task 9: the texts= column only was re-recorded once the slide banner's document drew its text: its letters "
    "are read back in the tiles the document draws, the ones on the screen, instead of the text drawer's one whole "
    "string. Nothing else of any line changed, and texts= only in the banner's segments.\n"
    "chat Task 12: one line's texts= gained an empty text in front (request-yes's second \"yes move\"): the banner's "
    "last "
    "letter has crossed the screen's left there and its document still draws the empty strip after it, which the "
    "documents' reader counts since character Task 7.\n"
    "The texts= column only was re-recorded once the banner's text was rasterized once, with the cut in the quads: the "
    "tiles start at the text's first letter instead of at the screen's left.";

// One press of a stretch: what the world is given before it, the press, and the state the frame it ends in must show.
struct PressStep
{
    std::function<void()> before{};
    std::function<ScenePress()> press;
    std::string reaches{};
    // The bytes (hex) that must be among the packets the GameServer got in some frame of the press.
    std::string sent{};
};

struct Stretch
{
    std::string name;
    std::function<void()> prepare{};
    std::vector<PressStep> steps;
    // A substring of the last frame's line.
    std::string needs{};
    // The frames' lines also show what the chat rooms' connections were given.
    bool rooms = false;
};

// The press one half unit inside and one outside each side of a box (the Hud canvas is 2.25 pixels a unit at 1080).
struct Edge
{
    float x;
    float y;
    std::string note;
};

std::vector<Edge> EdgesOf(float left, float top, float width, float height)
{
    const float midX = left + width / 2.0f + 0.5f;
    const float midY = top + height / 2.0f + 0.5f;
    return {{left + 0.5f, midY, "left-in"},
            {left - 0.5f, midY, "left-out"},
            {left + width - 0.5f, midY, "right-in"},
            {left + width + 0.5f, midY, "right-out"},
            {midX, top + 0.5f, "top-in"},
            {midX, top - 0.5f, "top-out"},
            {midX, top + height - 0.5f, "bottom-in"},
            {midX, top + height + 0.5f, "bottom-out"}};
}

ScenePress At(Gesture gesture, float x, float y, const char* note, Key key = Key{})
{
    return {gesture, Canvas::Hud, {x, y}, key, note};
}

ScenePress Typed(float x, float y, std::string_view text, const char* note)
{
    ScenePress press = At(Gesture::Text, x, y, note);
    press.text = std::string(text);
    return press;
}

class FriendScenesTest : public Client::Tests::GuiScene
{
protected:
    std::int32_t m_chat = 0;
    std::optional<Client::Tables::TextTable> m_gameTexts;

    using Manager = Client::Ui::OldWindowManager;

    Manager& Windows()
    {
        return m_world->OldWindows();
    }

    Client::Ui::OldWindow& Friends()
    {
        return Windows().windows.at(Windows().friends);
    }

    // The center of a control, in the Hud canvas' units.
    static ScenePress OnBase(const Client::Ui::OldWindowBase& base, Gesture gesture, const char* note)
    {
        return At(gesture, static_cast<float>(base.x) + static_cast<float>(base.width) / 2.0f,
                  static_cast<float>(base.y) + static_cast<float>(base.height) / 2.0f, note);
    }

    // A row of a list (0 the bottom one), at its text.
    static ScenePress OnRow(const Client::Ui::OldList& list, std::size_t size, std::int32_t row, Gesture gesture,
                            const char* note)
    {
        return At(gesture, static_cast<float>(list.base.x) + 20.0f,
                  static_cast<float>(Client::Ui::ListRowY(list, size, row)) + 4.0f, note);
    }

    // The title bar's buttons of a window (9 by 9 at y + 8): the cross at x + w - 16, stretch at x + w - 27 and
    // minimize at x + w - 0x26 with it.
    static ScenePress CrossOf(const Client::Ui::OldWindowBase& base, const char* note)
    {
        return At(Gesture::Left, static_cast<float>(base.x + base.width) - 16.0f + 4.5f,
                  static_cast<float>(base.y) + 8.0f + 4.5f, note);
    }
    static ScenePress StretchOf(const Client::Ui::OldWindowBase& base, const char* note)
    {
        return At(Gesture::Left, static_cast<float>(base.x + base.width) - 27.0f + 4.5f,
                  static_cast<float>(base.y) + 8.0f + 4.5f, note);
    }
    static ScenePress MinimizeOf(const Client::Ui::OldWindowBase& base, const char* note)
    {
        return At(Gesture::Left, static_cast<float>(base.x + base.width) - 38.0f + 4.5f,
                  static_cast<float>(base.y) + 8.0f + 4.5f, note);
    }

    void SetUp() override
    {
        Client::Tests::GuiScene::SetUp();
        if (!IsSkipped() && !HasFatalFailure())
            m_gameTexts = m_data->text;
    }

    // The recorded titles of the chats that a stretch opens by itself have PlainTexts' 994. A title is composed when it
    // is shown, with the scene's texts: these get that 994 until the next stretch.
    void TitleTheChatsPlainly()
    {
        constexpr std::size_t ChatTitleText = 994;
        m_data->text =
            Client::Tests::TextsWith(*m_data, {{ChatTitleText, Client::Tests::PlainTexts().lookup(ChatTitleText)}});
    }

    // The world as a stretch starts: no windows, the friends as the game has them before the list arrives.
    void StartAfresh()
    {
        m_data->text = m_gameTexts;
        constexpr int SettlingFrames = 6;
        for (int step = 0; step < SettlingFrames; ++step)
            Run("settle");
        m_world->Panels() = Client::Ui::PanelState{};
        m_world->Dialogs() = Client::Ui::DialogState{};
        m_world->GameUi().mouseOnUi = 0;
        m_world->Mouse().pendingClick = false;
        m_world->ChatInput() = Client::Ui::ChatInputState{};
        m_world->GameUi().focusedList = 0;
        m_world->GameUi().capture = 0;
        m_world->GameUi().rightDown = false;
        m_world->Mouse().leftHeld = false;
        m_world->OldWindows() = Manager{};
        Windows().listReceived = 0;
        m_world->OwnCharacter().level = 120;
    }

    void TheFriendsArrive(std::size_t count)
    {
        constexpr std::array<std::string_view, 12> Names{
            "Zorzal",     "Hornero",    Client::Tests::Nandu, "Tordo",    "Calandria", "Benteveo",
            "Carpintero", "Churrinche", "Jilguero",           "Chingolo", "Boyero",    "Cardenal"};
        constexpr std::array<std::uint8_t, 12> States{2, 0xff, 0, 1, 0xfd, 3, 0xfe, 0, 2, 0xff, 4, 1};
        for (std::size_t at = 0; at < count && at < Names.size(); ++at)
            Client::Ui::AddAFriend(Windows().friendModel, Names[at], 0, States[at]);
        Windows().listReceived = 1;
        Client::Ui::RefreshTheFriendTab(Windows());
    }

    void TheLettersArrive()
    {
        for (std::uint16_t index = 0; index < 8; ++index)
            Client::Ui::AddALetter(Windows().letterModel, index, index == 2 ? Client::Tests::Nandu : "Tordo",
                                   index == 3 ? Client::Tests::Mana : "Asado", "2026/12/13", "21:30", index % 2);
        Client::Ui::RefreshTheLettersTab(Windows());
    }

    // 0x48ee60 on the game's manager, as the scene's step builds a window (its globals and view).
    std::int32_t OpenThe(std::int32_t kind, std::int32_t x, std::int32_t y, std::string_view data, std::int32_t aux = 0)
    {
        return Client::Tests::OpenAnOldWindowIn(*m_world, kind, x, y, data, aux);
    }

    // `rooms`: the frame's line also holds what each chat room's connection was given in the frame.
    [[nodiscard]] Client::Tests::Probe Probe(bool rooms = false)
    {
        return [this, rooms](const Client::Tests::GuiScene&)
        {
            Manager& manager = Windows();
            std::string order;
            for (const std::int32_t id : manager.order)
            {
                const Client::Ui::OldWindow* window = Client::Ui::FindTheOldWindow(manager, id);
                if (window == nullptr)
                    continue;
                order += std::format(" {}:k{}@{},{} {}x{}/{}", id, static_cast<int>(window->kind), window->base.x,
                                     window->base.y, window->base.width, window->base.height, window->base.state);
                if (window->kind == Client::Ui::OldWindowKind::FriendsWindow)
                {
                    order += std::format(" tab={}", window->friends.currentTab);
                    for (const Client::Ui::OldWindow& tab : window->tabs)
                        order += std::format(" l{},{}", tab.tab.list.selection, tab.tab.list.scroll);
                }
                if (window->kind == Client::Ui::OldWindowKind::ChatWindow)
                    order += std::format(" chat mode={} lines={},{} users={} invite={} edit='{}',{}", window->chat.mode,
                                         window->chat.lines.selection, window->chat.lines.scroll,
                                         window->chat.users.selection, window->chat.invite.selection,
                                         Client::Tests::Escaped(window->chat.edit.text.Encoded()),
                                         window->chat.edit.text.Cursor());
                if (window->kind == Client::Ui::OldWindowKind::AddFriendBox)
                    order += std::format(" add edit='{}',{}", Client::Tests::Escaped(window->add.edit.text.Encoded()),
                                         window->add.edit.text.Cursor());
                if (window->kind == Client::Ui::OldWindowKind::LetterWriteWindow)
                    order +=
                        std::format(" write to='{}' subject='{}' body={}b prepared={} sending={}",
                                    Client::Tests::Escaped(window->letter.to.text.Encoded()),
                                    Client::Tests::Escaped(window->letter.subject.text.Encoded()),
                                    window->letter.text.text.Size(), window->letter.prepared, window->letter.sending);
            }
            const Client::Ui::OldWindowListPart& list = manager.windowList.list;
            return std::format("order[{} ]{} focusedEdit={} list[{}/{} cursor={} blink={:08x} barBlink={} "
                               "letterBlinks={} newLetter={} armed={}] offline={} modal={} onUi={}{}",
                               order, "", manager.focusedEdit, manager.windowList.base.state, manager.windowList.base.y,
                               list.cursor, std::bit_cast<std::uint32_t>(list.blink), list.barBlink, list.letterBlinks,
                               list.newLetter, list.armed, manager.offlineSent, manager.modal,
                               m_world->GameUi().mouseOnUi, rooms ? ChatServerBytes() : std::string());
        };
    }

    [[nodiscard]] std::vector<std::string> PlayedStretch(const Stretch& stretch)
    {
        StartAfresh();
        if (stretch.prepare)
            stretch.prepare();
        std::vector<std::string> lines{std::format("stretch {}", stretch.name)};
        for (std::size_t at = 0; at < stretch.steps.size(); ++at)
        {
            const PressStep& step = stretch.steps[at];
            if (step.before)
                step.before();
            const ScenePress press = step.press();
            const std::vector<std::string> frames = Play(press, Probe(stretch.rooms));
            for (const std::string& line : frames)
                lines.push_back(line);
            if (!step.sent.empty())
            {
                EXPECT_TRUE(std::ranges::any_of(frames,
                                                [&step](const std::string& line)
                                                {
                                                    const std::size_t sent = line.find(" | sent");
                                                    return sent != std::string::npos &&
                                                           line.find(step.sent, sent) != std::string::npos;
                                                }))
                    << stretch.name << " press " << at << " (" << press.note << ") sent nothing like " << step.sent;
            }
            if (!step.reaches.empty())
            {
                EXPECT_NE(lines.back().find(step.reaches), std::string::npos)
                    << stretch.name << " press " << at << " (" << press.note << ") did not reach " << step.reaches
                    << ": " << lines.back().substr(lines.back().find(" order["));
            }
        }
        if (!stretch.needs.empty())
        {
            EXPECT_NE(lines.back().find(stretch.needs), std::string::npos)
                << stretch.name << " did not reach " << stretch.needs << ": "
                << lines.back().substr(lines.back().find(" order["));
        }
        return lines;
    }

    static PressStep Press(std::function<ScenePress()> press, std::string reaches = {}, std::string sent = {})
    {
        return PressStep{
            .before = {}, .press = std::move(press), .reaches = std::move(reaches), .sent = std::move(sent)};
    }

    static PressStep Do(std::function<void()> before, std::function<ScenePress()> press, std::string reaches = {},
                        std::string sent = {})
    {
        return PressStep{.before = std::move(before),
                         .press = std::move(press),
                         .reaches = std::move(reaches),
                         .sent = std::move(sent)};
    }

    // The bar's friends button (582, 435) 52 by 18 opens the window, which asks for the list (C1 03 C0).
    Stretch Opening()
    {
        Stretch stretch{.name = "opening", .prepare = {}, .steps = {}, .needs = {}};
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 608.0f, 444.0f, "bar-friends"); }));
        stretch.steps.push_back(Press([] { return At(Gesture::Left, 608.0f, 444.0f, "bar-friends"); }, "tab=0"));
        stretch.steps.push_back(Do([this] { TheFriendsArrive(12); },
                                   [this] { return OnRow(Friends().tabs[0].tab.list, 12, 2, Gesture::Left, "row"); }));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindow& window = Friends();
                const float x = static_cast<float>(window.base.x) + 5.0f + 0x35 + 26.0f;
                return At(Gesture::Left, x, static_cast<float>(window.base.y) + 0x15 + 2 + 9.0f, "letters-header");
            },
            "tab=1"));
        stretch.steps.push_back(Do([this] { TheLettersArrive(); }, [this]
                                   { return OnRow(Friends().tabs[1].tab.list, 8, 3, Gesture::Left, "letter-row"); }));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindow& window = Friends();
                const float x = static_cast<float>(window.base.x) + 5.0f + 2 * 0x35 + 26.0f;
                return At(Gesture::Left, x, static_cast<float>(window.base.y) + 0x15 + 2 + 9.0f, "windows-header");
            },
            "tab=2"));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindow& window = Friends();
                const float x = static_cast<float>(window.base.x) + 5.0f + 26.0f;
                return At(Gesture::Left, x, static_cast<float>(window.base.y) + 0x15 + 2 + 9.0f, "friends-header");
            },
            "tab=0"));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindow& window = Friends();
                const float right =
                    static_cast<float>(window.base.x) + 5.0f + static_cast<float>(window.base.width - 10);
                return At(Gesture::Left, right - 6.0f, static_cast<float>(window.base.y) + 0x15 + 4 + 10.0f, "state");
            },
            "k1@"));
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Hover, "yes"); }));
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Left, "yes"); }));
        // The box tells its owner one step after the click.
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 100.0f, "after-yes"); }, "offline=1"));
        stretch.needs = "offline=1";
        return stretch;
    }

    // The window's first three buttons, each pressed: add opens the box, the others ask or do (the model is full).
    // The fourth writes a letter, whose window builds the scene's portrait (no models here, P-C212).
    Stretch Buttons()
    {
        Stretch stretch{.name = "buttons", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
            Windows().windows.at(Windows().friends).tabs[0].tab.list.selection = 3;
        };
        for (std::size_t button = 0; button < 3; ++button)
        {
            const char* note = "button";
            stretch.steps.push_back(
                Do([this] { EnsureTheFriends(); }, [this, button, note]
                   { return OnBase(Friends().tabs[0].tab.buttons[button].base, Gesture::Hover, note); }));
            stretch.steps.push_back(
                Press([this, button, note]
                      { return OnBase(Friends().tabs[0].tab.buttons[button].base, Gesture::Left, note); }));
            stretch.steps.push_back(Press([] { return At(Gesture::Key, 5.0f, 5.0f, "escape", Key::Escape); }));
        }
        return stretch;
    }

    // The add-a-friend box: the field takes "Ñandú" and OK is pressed; AddOk() sees OK's effect.
    Stretch AddBox(const char* name = "add-box")
    {
        Stretch stretch{.name = name, .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            OpenThe(Client::Ui::AddFriendCase, 200, 150, "Agregar", Friends().tabs[0].base.id);
        };
        const auto box = [this]() -> Client::Ui::OldWindow&
        {
            for (auto& [id, window] : Windows().windows)
                if (window.kind == Client::Ui::OldWindowKind::AddFriendBox)
                    return window;
            return Friends();
        };
        stretch.steps.push_back(Press([box] { return OnBase(box().add.edit.base, Gesture::Left, "field"); }));
        stretch.steps.push_back(Press(
            []
            {
                return Typed(300.0f, 170.0f,
                             "\xC3\x91"
                             "and\xC3\xBA",
                             "typed");
            },
            "add edit='\\xd1"));
        stretch.steps.push_back(Press([box] { return OnBase(box().add.buttons[0].base, Gesture::Hover, "ok"); }));
        stretch.steps.push_back(Press([box] { return OnBase(box().add.buttons[0].base, Gesture::Left, "ok"); }));
        return stretch;
    }

    // The box's OK tells its owner one step after the click: the idle step after it sends C1 0D C1 and the name.
    Stretch AddOk()
    {
        Stretch stretch = AddBox("add-ok");
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 100.0f, "after-ok"); }, {}, "c10dc1"));
        return stretch;
    }

    // Delete (the second button) asks, and the box's Yes sends C1 0D C3 and the name one step after the click.
    Stretch DeleteYes()
    {
        Stretch stretch{.name = "delete-yes", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
            Windows().windows.at(Windows().friends).tabs[0].tab.list.selection = 3;
        };
        stretch.steps.push_back(
            Press([this] { return OnBase(Friends().tabs[0].tab.buttons[1].base, Gesture::Left, "delete"); }));
        // The button's question is built one step after the click.
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 100.0f, "after-delete"); }, "k1@0,332"));
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Hover, "yes"); }));
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Left, "yes"); }));
        // The box tells its owner one step after the click, and the friends tab sends the delete.
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 100.0f, "after-yes"); }, {}, "c10dc3"));
        return stretch;
    }

    // A friend's request is a box opened from state (0x4a4440 from the C2), whose owner is -1: Yes sends C1 0E C2 01
    // and the requester's name.
    Stretch RequestYes()
    {
        Stretch stretch{.name = "request-yes", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
            OpenThe(Client::Ui::QuestionCase, 100, 60,
                    Client::Tests::OfRecordedBytes(Client::Tests::Nandu) + " quiere ser tu amigo");
            Client::Ui::OldWindow* box = TheBox();
            box->box.owner = -1;
            box->box.friendName = std::string(Client::Tests::Nandu);
        };
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Hover, "yes"); }));
        stretch.steps.push_back(Press([this] { return OnBase(TheBox()->box.buttons[0].base, Gesture::Left, "yes"); }));
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 100.0f, "after-yes"); }, {}, "c10ec2"));
        return stretch;
    }

    // A bar arrow of a list held for 20 frames (it scrolls on the press and repeats from the 17th step): the arrow at
    // the top of the bar, which takes the list to its end, and then the one at the bottom, which brings it back.
    Stretch Arrows()
    {
        Stretch stretch{.name = "list-arrows", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
        };
        const auto arrow = [this](bool bottom, const char* note)
        {
            const Client::Ui::OldList& list = Friends().tabs[0].tab.list;
            const auto inset = list.barMode == 1 ? 8 : 0;
            const auto margin = list.barMode != 1 ? 8 : 0;
            const auto x = static_cast<float>(list.base.x + inset - 0x15 + list.base.width) + 6.5f;
            const auto top = bottom ? list.base.y - (margin + 0xd) : list.base.y - list.base.height + margin;
            ScenePress press = At(Gesture::Held, x, static_cast<float>(top) + 6.5f, note);
            press.frames = 20;
            return press;
        };
        stretch.steps.push_back(Press([arrow] { return arrow(false, "arrow-top"); }));
        stretch.steps.push_back(Press([arrow] { return arrow(true, "arrow-bottom"); }));
        return stretch;
    }

    // The chat server's bytes of a frame, as the line shows them.
    std::string ChatServerBytes()
    {
        const std::string bytes = TakeTheChatRoomBytes();
        return bytes.empty() ? bytes : " | chat" + bytes;
    }

    // The server's answer to a chat request (C1 CA, 0x4dce10): a chat with "Calandria" in room 9 at the chat server.
    static std::vector<std::byte> TheRoomAnswer()
    {
        std::vector<std::byte> bytes(0x24, std::byte{0});
        bytes[0] = std::byte{0xc1};
        bytes[1] = std::byte{0x24};
        bytes[2] = std::byte{0xca};
        constexpr std::string_view Address = "10.0.0.9";
        for (std::size_t at = 0; at < Address.size(); ++at)
            bytes[3 + at] = static_cast<std::byte>(Address[at]);
        bytes[0x12] = std::byte{0x09};
        bytes[0x14] = std::byte{0x11};
        bytes[0x15] = std::byte{0x22};
        constexpr std::string_view Name = "Calandria";
        for (std::size_t at = 0; at < Name.size(); ++at)
            bytes[0x19 + at] = static_cast<std::byte>(Name[at]);
        bytes[0x23] = std::byte{0x01};
        return bytes;
    }

    // The chat the answer opens joins its room at the chat server (C1 10 00); its line (C1 04) and its leaving (C1 03
    // 01) go there too. The session's chat connections are fake sockets whose bytes the lines show.
    Stretch ChatRoom()
    {
        Stretch stretch{.name = "chat-room", .prepare = {}, .steps = {}, .needs = {}};
        stretch.rooms = true;
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
            EnableTheChatRooms();
        };
        const auto chat = [this]() -> Client::Ui::OldWindow&
        {
            for (auto& [id, window] : Windows().windows)
            {
                if (window.kind == Client::Ui::OldWindowKind::ChatWindow)
                    return window;
            }
            return Friends();
        };
        stretch.steps.push_back(Do([this] { Receive(TheRoomAnswer()); },
                                   [] { return At(Gesture::Hover, 320.0f, 100.0f, "answer"); }, "chat mode"));
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 330.0f, 100.0f, "connected"); }));
        stretch.steps.push_back(Press([chat] { return OnBase(chat().chat.edit.base, Gesture::Left, "field"); }));
        stretch.steps.push_back(Press([] { return Typed(100.0f, 100.0f, "hola", "typed"); }, "edit='hola',4"));
        stretch.steps.push_back(Press([] { return At(Gesture::Key, 100.0f, 100.0f, "enter", Key::Enter); }));
        stretch.steps.push_back(Press([chat] { return CrossOf(chat().base, "close-chat"); }));
        return stretch;
    }

    // A chat with a friend: the field takes "hola", Enter sends it, the invite button shows the list, a row and the
    // send button invite, and the cross closes it.
    Stretch Chat()
    {
        Stretch stretch{.name = "chat", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
            m_chat = Client::Tests::OpenAChatIn(*m_world, 40, 30, 1, 20);
            TitleTheChatsPlainly();
        };
        const auto chat = [this]() -> Client::Ui::OldWindow& { return Windows().windows.at(m_chat); };
        stretch.steps.push_back(Press([chat] { return OnBase(chat().chat.edit.base, Gesture::Left, "field"); }));
        stretch.steps.push_back(Press([] { return Typed(100.0f, 100.0f, "hola", "typed"); }, "edit='hola',4"));
        stretch.steps.push_back(Press([] { return At(Gesture::Key, 100.0f, 100.0f, "enter", Key::Enter); }));
        stretch.steps.push_back(
            Press([chat] { return OnBase(chat().chat.inviteButton.base, Gesture::Hover, "invite"); }));
        stretch.steps.push_back(
            Press([chat] { return OnBase(chat().chat.inviteButton.base, Gesture::Left, "invite"); }));
        // The button's message is handled one step later.
        stretch.steps.push_back(Press([] { return At(Gesture::Hover, 320.0f, 20.0f, "after-invite"); }, "mode=2"));
        stretch.steps.push_back(
            Press([chat]
                  { return OnRow(chat().chat.invite, chat().chat.invitable.size(), 0, Gesture::Left, "invite-row"); }));
        stretch.steps.push_back(
            Press([chat] { return OnBase(chat().chat.sendButton.base, Gesture::Left, "send-invite"); }));
        stretch.steps.push_back(Press(
            [chat] { return OnRow(chat().chat.lines, chat().chat.wrappedRows.size(), 3, Gesture::Left, "line"); }));
        stretch.steps.push_back(Press([chat] { return CrossOf(chat().base, "close-chat"); }));
        return stretch;
    }

    // A window moved by its bar, resized by its grip, minimized, stretched and closed.
    Stretch Moves()
    {
        Stretch stretch{.name = "moves", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
        };
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindowBase& base = Friends().base;
                ScenePress press = At(Gesture::Drag, static_cast<float>(base.x) + 80.0f,
                                      static_cast<float>(base.y) + 10.0f, "drag-title");
                press.to = {static_cast<float>(base.x) + 40.0f, static_cast<float>(base.y) - 30.0f};
                return press;
            }));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindowBase& base = Friends().base;
                ScenePress press = At(Gesture::Drag, static_cast<float>(base.x + base.width) - 5.0f,
                                      static_cast<float>(base.y + base.height) - 5.0f, "drag-grip");
                press.to = {static_cast<float>(base.x + base.width) + 30.0f,
                            static_cast<float>(base.y + base.height) + 20.0f};
                return press;
            }));
        stretch.steps.push_back(Press([this] { return StretchOf(Friends().base, "stretch"); }));
        stretch.steps.push_back(Press([this] { return StretchOf(Friends().base, "unstretch"); }));
        stretch.steps.push_back(Press([this] { return MinimizeOf(Friends().base, "minimize"); }));
        return stretch;
    }

    // The window list: F5 shows it, Enter chooses (which hides it), and the press after it walks the hero.
    Stretch List()
    {
        Stretch stretch{.name = "list", .prepare = {}, .steps = {}, .needs = {}};
        stretch.prepare = [this]
        {
            Client::Tests::OpenAChatIn(*m_world, 40, 30, 1, 3);
            m_chat = Client::Tests::OpenAChatIn(*m_world, 200, 80, 1, 3);
            Client::Tests::OpenAChatIn(*m_world, 340, 120, 2, 3);
            TitleTheChatsPlainly();
        };
        stretch.steps.push_back(Press([] { return At(Gesture::Key, 5.0f, 5.0f, "f5", Key::F5); }));
        stretch.steps.push_back(Press([] { return At(Gesture::Key, 5.0f, 5.0f, "f5-again", Key::F5); }));
        stretch.steps.push_back(Press([] { return At(Gesture::Key, 5.0f, 5.0f, "enter", Key::Enter); }));
        stretch.steps.push_back(Press(
            [this]
            {
                const Client::Ui::OldWindowBase& base = Windows().windowList.base;
                return At(Gesture::Left, static_cast<float>(base.x) + 10.0f,
                          static_cast<float>(Windows().windowList.list.bottom) - 8.0f, "walk-after-enter");
            }));
        return stretch;
    }

    // The friends window, opened again when a press closed it.
    void EnsureTheFriends()
    {
        if (Client::Ui::FindTheOldWindow(Windows(), Windows().friends) == nullptr || Windows().friends == 0)
        {
            Windows().listReceived = 1;
            Client::Tests::OpenTheFriendsIn(*m_world);
            TheFriendsArrive(12);
        }
    }

    // The question box of the stretch, opened again when a press answered it.
    Client::Ui::OldWindow* TheBox()
    {
        for (auto& [id, window] : Windows().windows)
        {
            if (window.kind == Client::Ui::OldWindowKind::MessageBox)
                return &window;
        }
        OpenThe(Client::Ui::QuestionCase, 100, 60, "Quieres borrar a un amigo de tu lista?");
        for (auto& [id, window] : Windows().windows)
        {
            if (window.kind == Client::Ui::OldWindowKind::MessageBox)
                return &window;
        }
        return nullptr;
    }

    using Rect = std::array<float, 4>;

    static Rect RectOfBase(const Client::Ui::OldWindowBase& base, float left = 0.0f, float top = 0.0f,
                           float width = -1.0f, float height = -1.0f)
    {
        return {static_cast<float>(base.x) + left, static_cast<float>(base.y) + top,
                width < 0.0f ? static_cast<float>(base.width) : width,
                height < 0.0f ? static_cast<float>(base.height) : height};
    }

    void AddEdges(Stretch& stretch, const std::function<Rect()>& rect, const std::function<void()>& before,
                  const std::string& name)
    {
        for (std::size_t edge = 0; edge < 8; ++edge)
        {
            stretch.steps.push_back(Do(before,
                                       [rect, edge, name]
                                       {
                                           const Rect box = rect();
                                           const Edge at = EdgesOf(box[0], box[1], box[2], box[3])[edge];
                                           return At(Gesture::Left, at.x, at.y, (name + "-" + at.note).c_str());
                                       }));
        }
    }

    // Each title button, the grip, a header, a tab button and a box's buttons one half unit inside and outside of each
    // side (the Hud canvas is 2.25 pixels a unit at 1080).
    Stretch Edges()
    {
        Stretch stretch{.name = "edges", .prepare = {}, .steps = {}, .needs = {}};
        const auto friends = [this] { EnsureTheFriends(); };
        const auto box = [this] { static_cast<void>(TheBox()); };
        AddEdges(
            stretch, [this]
            { return RectOfBase(Friends().base, static_cast<float>(Friends().base.width) - 16.0f, 8.0f, 9.0f, 9.0f); },
            friends, "cross");
        AddEdges(
            stretch, [this]
            { return RectOfBase(Friends().base, static_cast<float>(Friends().base.width) - 27.0f, 8.0f, 9.0f, 9.0f); },
            friends, "stretch");
        AddEdges(
            stretch, [this]
            { return RectOfBase(Friends().base, static_cast<float>(Friends().base.width) - 38.0f, 8.0f, 9.0f, 9.0f); },
            friends, "minimize");
        AddEdges(
            stretch,
            [this]
            {
                return RectOfBase(Friends().base, static_cast<float>(Friends().base.width) - 10.0f,
                                  static_cast<float>(Friends().base.height) - 10.0f, 9.0f, 9.0f);
            },
            friends, "grip");
        AddEdges(stretch, [this] { return RectOfBase(Friends().base, 5.0f, 23.0f, 53.0f, 19.0f); }, friends, "header");
        AddEdges(stretch, [this] { return RectOfBase(Friends().tabs[0].tab.buttons[0].base); }, friends, "tab-button");
        AddEdges(stretch, [this] { return RectOfBase(TheBox()->box.buttons[0].base); }, box, "box-yes");
        AddEdges(stretch, [this] { return RectOfBase(TheBox()->box.buttons[1].base); }, box, "box-no");
        return stretch;
    }

    static std::vector<Stretch> TheScript(FriendScenesTest& test)
    {
        std::vector<Stretch> stretches;
        stretches.push_back(test.Opening());
        stretches.push_back(test.Buttons());
        stretches.push_back(test.AddBox());
        stretches.push_back(test.Chat());
        // No letters: their steps build the portrait of the scene (models, P-C212), which this scene has none of.
        stretches.push_back(test.Moves());
        stretches.push_back(test.List());
        stretches.push_back(test.Edges());
        // The stretches after the first recording come last, so every earlier line keeps its counters.
        stretches.push_back(test.AddOk());
        stretches.push_back(test.DeleteYes());
        stretches.push_back(test.RequestYes());
        stretches.push_back(test.Arrows());
        stretches.push_back(test.ChatRoom());
        return stretches;
    }
};

// The rows of F5's list as they were recorded, "*Offline*" (the 995) for each of the three chats of the stretch "list".
// Their titles began with PlainTexts' 994, shorter than the game's, and 0x4a5943 takes such a title for one without
// names. MuRet composes the title when it is shown, so there is none like it any more and the row has the first name.
std::string WithTheRecordedRows(std::string line)
{
    constexpr std::size_t DrawnRows = 6;
    std::string named;
    std::string recorded;
    for (std::size_t row = 0; row < DrawnRows; ++row)
    {
        named += "|" + Client::Tests::Escaped(Client::Tests::Nandu);
        recorded += "|*Offline*";
    }
    if (const std::size_t at = line.find(named); at != std::string::npos)
        line.replace(at, named.size(), recorded);
    return line;
}

// Every press of the script does what it did with the ported windows (data/friends/presses.txt).
TEST_F(FriendScenesTest, ThePressesDoWhatTheyDid)
{
    std::vector<std::string> played;
    for (const Stretch& stretch : TheScript(*this))
    {
        try
        {
            for (std::string& line : PlayedStretch(stretch))
                played.push_back(stretch.name == "list" ? WithTheRecordedRows(std::move(line)) : std::move(line));
        }
        catch (const std::out_of_range& error)
        {
            ADD_FAILURE() << "the stretch " << stretch.name
                          << " looked for a window that was not there: " << error.what();
        }
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(FriendsData("presses.txt"), played, PressesHeader))
        ADD_FAILURE() << differ;
}
} // namespace
