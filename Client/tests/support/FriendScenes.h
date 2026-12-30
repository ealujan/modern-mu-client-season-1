#pragma once

#include "Audio/SoundId.h"
#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Letters.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "support/RecordedBytes.h"
#include "Crt/CrtRandom.h"
#include "Kernel/WorldState.h"
#include "Messenger/GameFriends.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/Text/Windows1252Measure.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "Ui/FriendModel.h"
#include "Ui/ChatInput.h"
#include "Ui/FriendWindows.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/LetterModel.h"
#include "Ui/LetterWindows.h"
#include "Ui/LetterWindowsDraw.h"
#include "Ui/OldControls.h"
#include "Ui/OldEditLines.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindows.h"
#include "Ui/UiCanvas.h"
#include "support/FakeGlyphRasterizer.h"
#include "support/FakeTextureStore.h"
#include "support/GameHudContexts.h"
#include "support/InventoryScenes.h"
#include "support/RecordingSink.h"

#include <gtest/gtest.h>
#include <utility>

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The old windows' scenes (interface step 6, social Task 7): the friends window, the add-a-friend box, the message
// boxes, the chats, the letters, the window list and the bar's friends icons in the states of data/friends/, drawn by
// the old windows' functions at their points of the frame, with the game's own texts and fake letters, so that a text
// is a textured quad named by its pixels.
namespace Client::Tests
{
inline constexpr std::string_view FriendHero = "Talas";
// The accented names are Windows-1252 bytes (an N with tilde, a u and an a with acute).
inline constexpr std::string_view Nandu = "\xD1"
                                          "and\xFA";
inline constexpr std::string_view Mana = "Man\xE1";

// What a portrait of a letter window draws: nothing here (the 3D one is the scene's), so the recording
// splits at the call.
struct PortraitCut
{
    std::size_t vertices = 0;
};

class FriendScene
{
public:
    static constexpr std::uint32_t Seed = 0x13579bdfu;

    FriendScene(const Tables::GameData& tables, Core::PixelSize size) : screen(size), data(tables)
    {
        sprites.Begin(size);
        texts = Messenger::OldWindowTextsOf(&*data.text);
    }

    Core::PixelSize screen;
    Kernel::WorldState world;
    Crt::CrtRandom random{Seed};
    std::optional<Audio::SoundId> sound;
    Render::SpriteBatch sprites;
    FakeGlyphRasterizer letters;
    FakeTextureStore store;
    Render::Text::TextCache cache{letters, store};
    RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Render::Frame::TextCacheDrawer text{cache, sprites, log};
    const Tables::GameData& data;
    Ui::OldWindowTexts texts;
    // The game's text is Windows-1252, as in the app: an accented letter of these UTF-8 names is two of its letters.
    Render::Text::Windows1252Measure gameMeasure{text};
    Ui::OldWindowMeasure measure{.measure = gameMeasure, .dcFont = Render::Text::FontKind::Normal, .screen = screen};

    // The DC as the frame before left it, so that what a window inherits shows in the recording.
    Render::Text::FontKind dcFont = Render::Text::FontKind::Bold;
    Render::Text::TextColors colors{.text = Render::PackedColor{0xff336699u},
                                    .background = Render::PackedColor{0xff112233u}};

    // The mouse in 640 x 480 and what the step's globals hold.
    std::int32_t mouseX = 0;
    std::int32_t mouseY = 0;
    bool leftHeld = false;
    bool leftClick = false;
    bool released = false;
    std::uint8_t mouseOnUi = 0;
    std::int32_t hovered = 0;
    std::int32_t capture = 0;
    std::int32_t pressedButton = 0;
    Ui::ChatFocus focus = Ui::ChatFocus::Game;
    std::int32_t focusedList = 0;
    std::int32_t wheel = 0;
    bool rightClick = false;
    bool doubleClick = false;
    std::int32_t mouseUpdateTime = 0;
    std::int32_t mouseUpdateTimeMax = 6;
    std::int32_t chatPlacement = 0;
    bool arrowHeld = false;
    std::vector<Ui::FriendSend> sent;
    std::vector<PortraitCut> cuts;

    Ui::OldWindowManager& Manager()
    {
        return world.OldWindows();
    }

    Ui::OldWindowGlobals Globals()
    {
        return Ui::OldWindowGlobals{.leftHeld = leftHeld,
                                    .leftClick = leftClick,
                                    .releasedClick = released,
                                    .mouseOnUi = mouseOnUi,
                                    .hovered = hovered,
                                    .capture = capture,
                                    .pressedButton = pressedButton,
                                    .keyboardFocus = focus,
                                    .sound = sound,
                                    .focusedList = focusedList,
                                    .wheel = wheel,
                                    .rightClick = rightClick,
                                    .doubleClick = doubleClick,
                                    .mouseUpdateTime = &mouseUpdateTime,
                                    .mouseUpdateTimeMax = &mouseUpdateTimeMax};
    }

    Ui::OldWindowStepView StepView()
    {
        Ui::OldWindowStepView view{.mouseX = 639,
                                   .mouseY = 479,
                                   .keyEdge = [](std::uint8_t /*key*/) { return false; },
                                   .keyDown = {},
                                   .chatOpen = false,
                                   .texts = &texts,
                                   .measure = &measure,
                                   .send = [this](const Ui::FriendSend& send) { sent.push_back(send); },
                                   .whisperTo = {},
                                   .openFriends = {}};
        view.portrait = [](Ui::OldPortraitPart& portrait, Ui::PortraitCallKind kind,
                           std::int32_t /*arg*/) -> Core::Expected<void, std::string>
        {
            if (kind == Ui::PortraitCallKind::Build)
                portrait.built = 1;
            return {};
        };
        view.heroName = std::string(FriendHero);
        return view;
    }
};

inline Ui::GameHudContext FriendContextOf(FriendScene& scene)
{
    Ui::GameHudContext context = HudContextOf(scene.world, scene.random, scene.sound, scene.sprites, scene.text);
    context.texts = &*scene.data.text;
    return context;
}

// 0x48ee60 on the scene's manager, at (x, y), with the title or the text in `data`.
inline std::int32_t OpenAnOldWindow(FriendScene& scene, std::int32_t kind, std::int32_t x, std::int32_t y,
                                    std::string_view data, std::int32_t aux = 0)
{
    const Ui::OldWindowGlobals globals = scene.Globals();
    const Ui::OldWindowStepView view = scene.StepView();
    const auto opened = Ui::CreateTheOldWindow(
        scene.Manager(), Ui::OldWindowRequest{.kind = kind, .x = x, .y = y, .data = data, .aux = aux, .flags = 0},
        scene.texts, scene.measure, &globals, &view);
    EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
    return opened.HasValue() ? opened.Value() : 0;
}

inline Ui::OldWindow& TheOldWindow(FriendScene& scene, std::int32_t id)
{
    return scene.Manager().windows.at(id);
}

// The friends window at its first place, with `count` of the twelve friends (the third is "Ñandú"; some are offline).
inline std::int32_t OpenTheFriends(FriendScene& scene, std::size_t count)
{
    constexpr std::array<std::string_view, 12> Names{"Zorzal",    "Hornero",  Nandu,        "Tordo",
                                                     "Calandria", "Benteveo", "Carpintero", "Churrinche",
                                                     "Jilguero",  "Chingolo", "Boyero",     "Cardenal"};
    constexpr std::array<std::uint8_t, 12> States{2, 0xff, 0, 1, 0xfd, 3, 0xfe, 0, 2, 0xff, 4, 1};
    const Ui::OldWindowGlobals globals = scene.Globals();
    const Ui::OldWindowStepView view = scene.StepView();
    const auto opened =
        Ui::OpenTheFriendsWindow(scene.Manager(), Ui::FriendsWindowX, Ui::FriendsWindowY, globals, view);
    EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
    for (std::size_t at = 0; at < count && at < Names.size(); ++at)
        Ui::AddAFriend(scene.Manager().friendModel, Names[at], 0, States[at]);
    Ui::RefreshTheFriendTab(scene.Manager());
    return scene.Manager().friends;
}

inline Ui::OldWindow& TheFriendsWindow(FriendScene& scene)
{
    return TheOldWindow(scene, scene.Manager().friends);
}

inline void TheFriendsTab(FriendScene& scene, std::int32_t tab)
{
    TheFriendsWindow(scene).friends.currentTab = tab;
}

// Thirty windows of the windows tab, with one chosen.
inline void ThirtyWindowRows(FriendScene& scene)
{
    Ui::OldWindow& tab = TheFriendsWindow(scene).tabs[Ui::WindowsTabNumber];
    for (std::int32_t row = 0; row < 30; ++row)
        tab.tab.windows.push_back(Ui::WindowRow{.selected = 0,
                                                .id = 100 + row,
                                                .title = std::format("Ventana {:02}", row),
                                                .chat = std::nullopt,
                                                .aux = 0});
    Ui::SelectInTheList(tab.tab.list, tab.tab.windows.size(), 4);
}

// Eight letters, four of them unread, with an accent in a subject.
inline void EightLetters(FriendScene& scene)
{
    Ui::LetterModel& model = scene.Manager().letterModel;
    for (std::uint16_t index = 0; index < 8; ++index)
        Ui::AddALetter(model, index, index == 2 ? Nandu : std::string_view("Tordo"),
                       index == 3 ? Mana : std::string_view("Asado"), "2026/12/1" + std::to_string(index % 10),
                       "21:3" + std::to_string(index % 10), index % 2);
    Ui::RefreshTheLettersTab(scene.Manager());
}

// A chat of the hero with `members` more people and `lines` lines of text, at (x, y).
inline std::int32_t OpenAChatWith(FriendScene& scene, std::int32_t x, std::int32_t y, std::size_t members,
                                  std::size_t lines)
{
    constexpr std::array<std::string_view, 3> Others{Nandu, "Zorzal", "Hornero"};
    const std::int32_t id = OpenAnOldWindow(scene, Ui::ChatCase, x, y, "Charla");
    Ui::OldWindow& chat = TheOldWindow(scene, id);
    Ui::AddTheChatToTheList(scene.Manager(), id);
    EXPECT_TRUE(Ui::AddAChatMember(scene.Manager(), chat, FriendHero, 0, 0, FriendHero, &scene.measure).HasValue());
    for (std::size_t member = 0; member < members && member < Others.size(); ++member)
        EXPECT_TRUE(Ui::AddAChatMember(scene.Manager(), chat, Others[member], static_cast<std::uint8_t>(member + 1), 0,
                                       FriendHero, &scene.measure)
                        .HasValue());
    for (std::size_t line = 0; line < lines; ++line)
    {
        const bool system = line % 7 == 0;
        const std::string text =
            line % 5 == 4
                ? std::format("Un mensaje largo numero {} con muchas palabras para que se parta en filas", line)
                : std::format("hola {}", line);
        EXPECT_TRUE(Ui::AddAChatLine(scene.Manager(), chat,
                                     system ? std::uint8_t{0xff} : static_cast<std::uint8_t>(line % 2), text,
                                     system ? 1 : 3, 0, &scene.measure)
                        .HasValue());
    }
    return id;
}

inline void ThePortraitCut(FriendScene& scene, std::size_t vertices)
{
    scene.cuts.push_back(PortraitCut{.vertices = vertices});
}

// What a state draws: the windows in the manager's order and the window list (stage "old windows"), or the bar's
// friends icons.
enum class FriendPiece : std::uint8_t
{
    Windows,
    Icons,
};

struct FriendCase
{
    std::string name;
    FriendPiece piece = FriendPiece::Windows;
    std::function<void(FriendScene&)> setUp;
    // The icons are drawn `frames` times and the case is the last draw.
    int frames = 1;
};

inline std::string_view PieceName(FriendPiece piece)
{
    return piece == FriendPiece::Windows ? "windows" : "icons";
}

inline void SetTheMouseOver(FriendScene& scene, const Ui::OldWindowBase& base)
{
    scene.mouseX = base.x + base.width / 2;
    scene.mouseY = base.y + base.height / 2;
}

// ---- the states -------------------------------------------------------------------------------------------------

inline void TheMessageBox(FriendScene& scene, std::int32_t kind, bool hover, bool press)
{
    // The recordings have this literal's UTF-8 read as windows-1252, a letter for each byte.
    const std::int32_t id =
        OpenAnOldWindow(scene, kind, 120, 100,
                        Core::DecodeWindows1252("Quieres borrar a Ñandú de tu lista de amigos y perder sus cartas?"));
    Ui::OldWindow& box = TheOldWindow(scene, id);
    if (hover)
        SetTheMouseOver(scene, box.box.buttons[0].base);
    if (press)
        box.box.buttons[0].pressed = 1;
}

inline void TheFriendsTabWith(FriendScene& scene, std::size_t count, bool checked, std::int32_t hoverTab)
{
    OpenTheFriends(scene, count);
    scene.Manager().offlineSent = checked ? 1 : 0;
    TheFriendsWindow(scene).friends.hoverTab = hoverTab;
    Ui::SelectInTheList(TheFriendsWindow(scene).tabs[Ui::FriendTabNumber].tab.list, count, 3);
}

inline void TheFriendsTabScrolled(FriendScene& scene)
{
    TheFriendsTabWith(scene, 12, false, 0);
    Ui::OldList& list = TheFriendsWindow(scene).tabs[Ui::FriendTabNumber].tab.list;
    Ui::ScrollTheList(list, 12, 10000);
    scene.focusedList = list.base.id;
}

inline void TheWindowsTab(FriendScene& scene)
{
    OpenTheFriends(scene, 3);
    ThirtyWindowRows(scene);
    TheFriendsTab(scene, Ui::WindowsTabNumber);
}

inline void TheLettersTab(FriendScene& scene)
{
    OpenTheFriends(scene, 3);
    EightLetters(scene);
    TheFriendsTab(scene, Ui::LettersTabNumber);
    Ui::SelectInTheList(TheFriendsWindow(scene).tabs[Ui::LettersTabNumber].tab.list, 8, 2);
}

inline void TheLettersTabSortedBySender(FriendScene& scene)
{
    TheLettersTab(scene);
    scene.Manager().letterModel.sortMode = Ui::BySenderLetters;
    scene.mouseX = 420;
    scene.mouseY = 310;
}

inline void TheFriendsWindowDragged(FriendScene& scene)
{
    TheFriendsTabWith(scene, 12, true, 1);
    Ui::OldWindow& window = TheFriendsWindow(scene);
    window.base.x = 520;
    window.base.state = Ui::DraggedWindow;
}

inline void TheFriendsWindowResized(FriendScene& scene)
{
    TheFriendsTabWith(scene, 12, false, 0);
    Ui::OldWindow& window = TheFriendsWindow(scene);
    window.base.width = 300;
    window.base.height = 220;
    window.base.state = Ui::ResizedWindow;
}

inline void TheFriendsWindowBehindABox(FriendScene& scene)
{
    TheFriendsTabWith(scene, 6, false, 0);
    TheMessageBox(scene, Ui::QuestionCase, false, false);
}

inline std::int32_t TheAddBox(FriendScene& scene, std::string_view typed)
{
    OpenTheFriends(scene, 3);
    const std::int32_t id =
        OpenAnOldWindow(scene, Ui::AddFriendCase, 200, 150, "Agregar", TheFriendsWindow(scene).tabs[0].base.id);
    Ui::OldWindow& box = TheOldWindow(scene, id);
    box.add.edit.text.SetEncoded(typed);
    scene.focus = Ui::ChatFocus::OldWindow;
    scene.Manager().focusedEdit = box.add.edit.base.id;
    return id;
}

inline void TheAddBoxTyped(FriendScene& scene)
{
    TheAddBox(scene, Nandu);
}

inline void TheAddBoxHoverOk(FriendScene& scene)
{
    const std::int32_t id = TheAddBox(scene, "Tordo");
    SetTheMouseOver(scene, TheOldWindow(scene, id).add.buttons[0].base);
}

inline void TheAddBoxPressedCancel(FriendScene& scene)
{
    const std::int32_t id = TheAddBox(scene, "Tordo");
    Ui::OldWindow& box = TheOldWindow(scene, id);
    SetTheMouseOver(scene, box.add.buttons[1].base);
    box.add.buttons[1].pressed = 1;
}

inline void TheChatWithTwoMembers(FriendScene& scene)
{
    const std::int32_t id = OpenAChatWith(scene, 100, 60, 1, 20);
    TheOldWindow(scene, id).chat.edit.text.SetText("hola");
    scene.focus = Ui::ChatFocus::OldWindow;
    scene.Manager().focusedEdit = TheOldWindow(scene, id).chat.edit.base.id;
}

inline void TheChatWithInvites(FriendScene& scene)
{
    OpenTheFriends(scene, 12);
    const std::int32_t id = OpenAChatWith(scene, 100, 60, 1, 20);
    Ui::OldWindow& chat = TheOldWindow(scene, id);
    chat.chat.mode = 2;
    Ui::FillTheInvites(scene.Manager(), chat, FriendHero);
    chat.chat.edit.text.SetText("hola");
    SetTheMouseOver(scene, chat.chat.inviteButton.base);
}

inline void TheChatOfThree(FriendScene& scene)
{
    OpenAChatWith(scene, 100, 60, 3, 12);
}

inline void TwoChats(FriendScene& scene)
{
    const std::int32_t first = OpenAChatWith(scene, 60, 40, 1, 8);
    OpenAChatWith(scene, 300, 120, 2, 6);
    TheOldWindow(scene, first).chat.edit.text.SetText("hola");
}

inline std::int32_t TheReadLetter(FriendScene& scene, std::int32_t type)
{
    const std::int32_t id = OpenAnOldWindow(scene, Ui::LetterReadCase, 100, 80, "Carta");
    const std::string body = "Hola Talas\nTe espero en Lorencia a las nueve para el asado, trae las pociones y el "
                             "mapa del evento.\nLa tercera fila\nLa cuarta\nLa quinta\nLa sexta\nUn abrazo";
    EXPECT_TRUE(Ui::SetTheLetter(scene.Manager(), TheOldWindow(scene, id),
                                 Ui::LetterEntry{.selected = 0,
                                                 .index = 3,
                                                 .name = "Tordo",
                                                 .subject = std::string(Mana),
                                                 .date = "2026/12/13",
                                                 .time = "21:30",
                                                 .type = type},
                                 body, &scene.measure)
                    .HasValue());
    return id;
}

inline void TheLetterRead(FriendScene& scene)
{
    TheReadLetter(scene, 1);
}

inline void TheLetterReadHoverButton(FriendScene& scene)
{
    const std::int32_t id = TheReadLetter(scene, 1);
    SetTheMouseOver(scene, TheOldWindow(scene, id).letter.buttons[1].base);
}

inline void TheLetterReadPressedButton(FriendScene& scene)
{
    const std::int32_t id = TheReadLetter(scene, 0);
    Ui::OldWindow& read = TheOldWindow(scene, id);
    SetTheMouseOver(scene, read.letter.buttons[0].base);
    read.letter.buttons[0].pressed = 1;
}

inline void TheLetterReadDragged(FriendScene& scene)
{
    const std::int32_t id = TheReadLetter(scene, 1);
    Ui::OldWindow& read = TheOldWindow(scene, id);
    read.base.x = 400;
    read.base.state = Ui::DraggedWindow;
}

inline void TheLetterReadWithAChatAbove(FriendScene& scene)
{
    TheReadLetter(scene, 1);
    OpenAChatWith(scene, 150, 100, 1, 6);
}

inline std::int32_t TheWrittenLetter(FriendScene& scene, bool scrolled)
{
    const std::int32_t id = OpenAnOldWindow(scene, Ui::LetterWriteCase, 100, 80, "Escribir");
    Ui::OldWindow& write = TheOldWindow(scene, id);
    write.letter.to.text.SetText("Tordo");
    write.letter.subject.text.SetEncoded(Mana);
    std::string body;
    for (int row = 1; row <= 12; ++row)
        body += std::format("Fila {} del cuerpo\r\n", row);
    write.letter.text.text.SetText(body);
    write.letter.text.text.SetCursor(body.size());
    scene.focus = Ui::ChatFocus::OldWindow;
    scene.Manager().focusedEdit = write.letter.text.base.id;
    if (scrolled)
        write.letter.text.firstLine = 3;
    return id;
}

inline void TheLetterWritten(FriendScene& scene)
{
    TheWrittenLetter(scene, false);
}

inline void TheLetterWrittenScrolled(FriendScene& scene)
{
    TheWrittenLetter(scene, true);
}

inline void TheLetterWrittenHoverSend(FriendScene& scene)
{
    const std::int32_t id = TheWrittenLetter(scene, true);
    SetTheMouseOver(scene, TheOldWindow(scene, id).letter.buttons[0].base);
}

inline void TheLetterWrittenDragged(FriendScene& scene)
{
    const std::int32_t id = TheWrittenLetter(scene, false);
    Ui::OldWindow& write = TheOldWindow(scene, id);
    write.base.x = 300;
    write.base.state = Ui::DraggedWindow;
}

inline void TheWindowListWithChats(FriendScene& scene)
{
    OpenAChatWith(scene, 60, 40, 1, 3);
    const std::int32_t second = OpenAChatWith(scene, 200, 80, 1, 3);
    OpenAChatWith(scene, 340, 120, 2, 3);
    Ui::MarkTheChatWaiting(scene.Manager(), second, scene.sound);
    Ui::ShowTheWindowList(scene.Manager(), 1);
    scene.Manager().windowList.list.blink = 0.5f;
    scene.Manager().windowList.list.blinkStep = 0.25f;
}

inline void TheWindowListHidden(FriendScene& scene)
{
    OpenAChatWith(scene, 60, 40, 1, 3);
}

inline void TheWindowListWithAMinimizedChat(FriendScene& scene)
{
    TheWindowListWithChats(scene);
    scene.Manager().windowList.list.blinkStep = 0.0f;
    const std::int32_t first = scene.Manager().windowList.list.chats.front();
    TheOldWindow(scene, first).base.state = Ui::MinimizedWindow;
}

inline void TheFriendsAndAChat(FriendScene& scene)
{
    TheFriendsTabWith(scene, 4, false, 0);
    OpenAChatWith(scene, 40, 30, 1, 5);
}

inline void TheLettersAndTheirWindows(FriendScene& scene)
{
    TheLettersTab(scene);
    TheReadLetter(scene, 0);
    TheWrittenLetter(scene, false);
}

// The icons: with the friends window open or not, a new letter or not, waiting chats or not.
inline void TheIcons(FriendScene& scene, bool friendsOpen, bool newLetter, bool waiting, bool unread)
{
    if (friendsOpen)
        OpenTheFriends(scene, 2);
    Ui::OldWindowManager& manager = scene.Manager();
    manager.windowList.base.x = 0x246;
    manager.windowList.list.bottom = 0x1b3;
    manager.windowList.list.newLetter = newLetter ? 1 : 0;
    if (unread)
        Ui::AddALetter(manager.letterModel, 1, "Tordo", "Asado", "2026/12/13", "21:30", 0);
    else
        Ui::AddALetter(manager.letterModel, 1, "Tordo", "Asado", "2026/12/13", "21:30", 1);
    if (waiting)
        manager.windowList.list.waiting.push_back(77);
}

inline std::vector<FriendCase> FriendStates()
{
    using Scene = FriendScene;
    std::vector<FriendCase> cases;
    const auto add = [&cases](std::string name, std::function<void(Scene&)> setUp)
    { cases.push_back(FriendCase{.name = std::move(name), .setUp = std::move(setUp)}); };
    add("box-modal-question", [](Scene& s) { TheMessageBox(s, Ui::ModalQuestionCase, false, false); });
    add("box-modal-notice", [](Scene& s) { TheMessageBox(s, Ui::ModalNoticeCase, true, false); });
    add("box-question-hover", [](Scene& s) { TheMessageBox(s, Ui::QuestionCase, true, false); });
    add("box-notice-pressed", [](Scene& s) { TheMessageBox(s, Ui::NoticeCase, true, true); });
    add("friends-12", [](Scene& s) { TheFriendsTabWith(s, 12, false, 0); });
    add("friends-12-checked-hover-tab", [](Scene& s) { TheFriendsTabWith(s, 12, true, 2); });
    add("friends-2", [](Scene& s) { TheFriendsTabWith(s, 2, false, 1); });
    add("friends-0", [](Scene& s) { TheFriendsTabWith(s, 0, false, 0); });
    add("friends-12-scrolled-keys", TheFriendsTabScrolled);
    add("friends-12-mouse-over-name",
        [](Scene& s)
        {
            TheFriendsTabWith(s, 12, false, 0);
            s.mouseX = 420;
            s.mouseY = 310;
        });
    add("friends-dragged", TheFriendsWindowDragged);
    add("friends-resized", TheFriendsWindowResized);
    add("friends-behind-a-box", TheFriendsWindowBehindABox);
    add("friends-windows-tab", TheWindowsTab);
    add("friends-letters-tab", TheLettersTab);
    add("friends-letters-sorted-hover", TheLettersTabSortedBySender);
    add("friends-and-a-chat", TheFriendsAndAChat);
    add("add-box-typed", TheAddBoxTyped);
    add("add-box-hover-ok", TheAddBoxHoverOk);
    add("add-box-pressed-cancel", TheAddBoxPressedCancel);
    add("chat-two-members", TheChatWithTwoMembers);
    add("chat-invites", TheChatWithInvites);
    add("chat-three", TheChatOfThree);
    add("chats-two", TwoChats);
    add("letter-read", TheLetterRead);
    add("letter-read-hover", TheLetterReadHoverButton);
    add("letter-read-pressed-new", TheLetterReadPressedButton);
    add("letter-read-dragged", TheLetterReadDragged);
    add("letter-read-under-a-chat", TheLetterReadWithAChatAbove);
    add("letter-write", TheLetterWritten);
    add("letter-write-scrolled", TheLetterWrittenScrolled);
    add("letter-write-hover", TheLetterWrittenHoverSend);
    add("letter-write-dragged", TheLetterWrittenDragged);
    add("letters-and-tab", TheLettersAndTheirWindows);
    add("window-list-three-chats", TheWindowListWithChats);
    add("window-list-hidden", TheWindowListHidden);
    add("window-list-minimized-one", TheWindowListWithAMinimizedChat);
    struct Variant
    {
        std::string_view name;
        bool friendsOpen;
        bool newLetter;
        bool waiting;
        bool unread;
    };
    constexpr std::array<Variant, 6> Variants{{{"icons-plain", false, false, false, false},
                                               {"icons-unread", false, false, false, true},
                                               {"icons-new-letter", false, true, false, true},
                                               {"icons-waiting", false, false, true, false},
                                               {"icons-friends-open-waiting", true, false, true, true},
                                               {"icons-friends-open-new-letter", true, true, false, true}}};
    for (const Variant& variant : Variants)
    {
        for (int frame = 0; frame < 24; ++frame)
        {
            cases.push_back(
                FriendCase{.name = std::format("{}-{:02}", variant.name, frame),
                           .piece = FriendPiece::Icons,
                           .setUp = [variant](Scene& s)
                           { TheIcons(s, variant.friendsOpen, variant.newLetter, variant.waiting, variant.unread); },
                           .frames = frame + 1});
        }
    }
    return cases;
}

inline constexpr std::array<Core::PixelSize, 2> FriendScreens{{{1024, 768}, {1920, 1080}}};

// The context and the view the "old windows" stage gives its draw, on the scene's text and DC, measured on `screen`
// (the canvas's area), with a portrait that only marks its place; `body` gets them.
template <typename Body> inline void WithTheFriendDraw(FriendScene& scene, Core::PixelSize screen, const Body& body)
{
    Ui::OldWindowManager& manager = scene.Manager();
    const Ui::OldWindowDrawContext windowContext{.screen = screen,
                                                 .measure = scene.gameMeasure,
                                                 .dcFont = scene.dcFont,
                                                 .textColors = scene.colors,
                                                 .arrowHeld = scene.arrowHeld};
    const Ui::OldWindowGlobals globals = scene.Globals();
    const Ui::OldWindowStepView step = scene.StepView();
    const Ui::OldWindowDrawView view{
        .mouseX = scene.mouseX,
        .mouseY = scene.mouseY,
        .leftClick = scene.leftClick,
        .friendsOpen = manager.friends != 0,
        .texts = &scene.texts,
        .focusedList = scene.focusedList,
        .focusedEdit = scene.focus == Ui::ChatFocus::OldWindow ? manager.focusedEdit : 0,
        .chatPlacement = scene.chatPlacement,
        .portrait = [&scene](Ui::OldPortraitPart& /*part*/) -> Core::Expected<void, std::string>
        {
            ThePortraitCut(scene, scene.sprites.Vertices().size());
            return {};
        },
        .globals = &globals,
        .stepView = &step};
    body(windowContext, view);
}

// The state's piece walked as the frame walks it: the old windows and the window list (stage "old windows") on the Hud
// canvas, with a portrait that only marks its place and nothing shown (the pictures are the documents' own tests); or
// the friends icons filled.
inline void DrawTheFriendPiece(FriendScene& scene, const FriendCase& state)
{
    Ui::GameHudContext context = FriendContextOf(scene);
    const Ui::HudCanvasScope canvas(context, Render::Canvas::Hud);
    Ui::OldWindowManager& manager = scene.Manager();
    if (state.piece == FriendPiece::Icons)
    {
        for (int frame = 0; frame < state.frames; ++frame)
            static_cast<void>(Ui::FillTheFriendIcons(manager));
        return;
    }
    WithTheFriendDraw(scene, context.canvas.area,
                      [&](const Ui::OldWindowDrawContext& windowContext, const Ui::OldWindowDrawView& view)
                      {
                          const auto shown = [](const Ui::OldWindowView& /*window*/) {};
                          ASSERT_TRUE(Ui::WalkTheOldWindows(manager, windowContext, view, shown).HasValue());
                          ASSERT_TRUE(Ui::WalkTheWindowList(manager, windowContext, view, shown).HasValue());
                      });
}

inline std::string FriendTextureName(const FakeTextureStore& store, std::optional<Render::TextureSlot> slot)
{
    return InventoryTextureName(store, slot);
}

// What the old windows hold after a draw: each window's kind, base, state and flags, its EDITs, lists and buttons, the
// window list's blinks and the manager's drawn mark.
// A field's text as one line of a recording: a byte outside printable ASCII, a backslash and a quote as \xNN.
inline std::string EscapedField(std::string_view text)
{
    std::string escaped;
    for (const char character : text)
    {
        const auto byte = static_cast<unsigned char>(character);
        if (byte < 0x20 || byte >= 0x7f || character == '\\' || character == '\'')
            escaped += std::format("\\x{:02x}", byte);
        else
            escaped += character;
    }
    return escaped;
}

inline std::string ControlsOfTheWindows(Ui::OldWindowManager& manager)
{
    const auto base = [](const Ui::OldWindowBase& window)
    {
        return std::format("{},{},{}x{}/{}/{}", window.x, window.y, window.width, window.height, window.state,
                           window.flags);
    };
    const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
    const auto list = [&](const Ui::OldList& item)
    {
        return std::format("{} s{} c{} bar {:08x},{:08x},{:08x},{:08x}", base(item.base), item.scroll, item.selection,
                           bits(item.barTop), bits(item.barBottom), bits(item.thumbY), bits(item.thumbHeight));
    };
    const auto button = [&](const Ui::OldButton& item)
    {
        return std::format("{} p{} '{}'", base(item.base), item.pressed,
                           EscapedField(RecordedBytes(item.label.value_or("-"))));
    };
    const auto edit = [&](const Ui::OldEdit& item)
    {
        return std::format("{} draws={} caret={:08x} line={} bar {:08x},{:08x},{:08x},{:08x} text='{}'",
                           base(item.base), item.draws, bits(item.caretHeight), item.firstLine, bits(item.barTop),
                           bits(item.barBottom), bits(item.thumbY), bits(item.thumbHeight),
                           EscapedField(item.text.Encoded()));
    };
    std::string text;
    for (const std::int32_t id : manager.order)
    {
        Ui::OldWindow* window = Ui::FindTheOldWindow(manager, id);
        if (window == nullptr)
            continue;
        text += std::format(" W{}[{} k{}", id, base(window->base), static_cast<int>(window->kind));
        switch (window->kind)
        {
        case Ui::OldWindowKind::MessageBox:
            text += std::format(" b0[{}] b1[{}]", button(window->box.buttons[0]), button(window->box.buttons[1]));
            break;
        case Ui::OldWindowKind::FriendsWindow:
            for (const Ui::OldWindow& tab : window->tabs)
            {
                text += std::format(" T[{}", list(tab.tab.list));
                for (const Ui::OldButton& item : tab.tab.buttons)
                    text += std::format(" b[{}]", button(item));
                text += "]";
            }
            break;
        case Ui::OldWindowKind::AddFriendBox:
            text += std::format(" edit[{}] b0[{}] b1[{}]", edit(window->add.edit), button(window->add.buttons[0]),
                                button(window->add.buttons[1]));
            break;
        case Ui::OldWindowKind::ChatWindow:
            text += std::format(" lines[{}] users[{}] invite[{}] edit[{}] ib[{}] sb[{}]", list(window->chat.lines),
                                list(window->chat.users), list(window->chat.invite), edit(window->chat.edit),
                                button(window->chat.inviteButton), button(window->chat.sendButton));
            break;
        case Ui::OldWindowKind::LetterReadWindow:
            text += std::format(" lines[{}]", list(window->letter.lines));
            for (const Ui::OldButton& item : window->letter.buttons)
                text += std::format(" b[{}]", button(item));
            break;
        case Ui::OldWindowKind::LetterWriteWindow:
            text += std::format(" to[{}] subject[{}] body[{}]", edit(window->letter.to), edit(window->letter.subject),
                                edit(window->letter.text));
            for (const Ui::OldButton& item : window->letter.buttons)
                text += std::format(" b[{}]", button(item));
            break;
        default:
            break;
        }
        text += "]";
    }
    const Ui::OldWindowListPart& windowList = manager.windowList.list;
    text += std::format(" list[{} h{} blink={:08x} step={:08x} row={:08x} cursor={} barBlink={} letterBlinks={} "
                        "newLetter={}] drawn={} focusedEdit={} offline={}",
                        base(manager.windowList.base), windowList.bottom, bits(windowList.blink),
                        bits(windowList.blinkStep), bits(windowList.rowHeight), windowList.cursor, windowList.barBlink,
                        windowList.letterBlinks, windowList.newLetter, manager.drawn, manager.focusedEdit,
                        manager.offlineSent);
    return text;
}

inline std::string ControlsOf(FriendScene& scene)
{
    return ControlsOfTheWindows(scene.Manager());
}

// ---- the game's world (the presses' scene) ------------------------------------------------------------------------

// Six pixels a byte and 13 high, whatever the screen: what the windows built outside the step measure with.
class PlainMeasure final : public Render::Text::ITextMeasure
{
public:
    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        return {static_cast<int>(Core::LettersIn(text)) * 6, 13};
    }
};

// What the step's globals hold in the game's world.
inline Ui::OldWindowGlobals GlobalsOfTheWorld(Kernel::WorldState& world)
{
    return Ui::OldWindowGlobals{.leftHeld = world.Mouse().leftHeld,
                                .leftClick = world.Mouse().pendingClick,
                                .releasedClick = world.Mouse().releasedClick,
                                .mouseOnUi = world.GameUi().mouseOnUi,
                                .hovered = world.GameUi().hovered,
                                .capture = world.GameUi().capture,
                                .pressedButton = world.GameUi().pressedButton,
                                .keyboardFocus = world.ChatInput().focus,
                                .sound = world.LastSoundId(),
                                .focusedList = world.GameUi().focusedList,
                                .wheel = world.GameUi().wheel,
                                .rightClick = world.GameUi().rightClick,
                                .doubleClick = world.GameUi().doubleClick,
                                .mouseUpdateTime = &world.Mouse().updateTime,
                                .mouseUpdateTimeMax = &world.Mouse().updateTimeMax};
}

inline const Ui::OldWindowTexts& PlainTexts()
{
    static const auto numbered = [](std::size_t index) { return "t" + std::to_string(index); };
    static const Ui::OldWindowTexts texts{.notice = "Aviso",
                                          .question = "Pregunta",
                                          .yes = "Si",
                                          .no = "No",
                                          .lookup = numbered,
                                          .recordLookup = numbered};
    return texts;
}

inline const Ui::OldWindowMeasure& PlainWindowMeasure()
{
    static const PlainMeasure plain;
    static const Ui::OldWindowMeasure measure{
        .measure = plain, .dcFont = Render::Text::FontKind::Normal, .screen = Core::PixelSize{640, 480}};
    return measure;
}

// 0x48ee60 on the world's manager.
inline std::int32_t OpenAnOldWindowIn(Kernel::WorldState& world, std::int32_t kind, std::int32_t x, std::int32_t y,
                                      std::string_view data, std::int32_t aux = 0)
{
    const Ui::OldWindowGlobals globals = GlobalsOfTheWorld(world);
    Ui::OldWindowStepView view{.texts = &PlainTexts(), .measure = &PlainWindowMeasure()};
    // The letters' portrait is the scene's: here it only marks itself built.
    view.portrait = [](Ui::OldPortraitPart& portrait, Ui::PortraitCallKind call,
                       std::int32_t /*arg*/) -> Core::Expected<void, std::string>
    {
        if (call == Ui::PortraitCallKind::Build)
            portrait.built = 1;
        return {};
    };
    const auto opened = Ui::CreateTheOldWindow(
        world.OldWindows(), Ui::OldWindowRequest{.kind = kind, .x = x, .y = y, .data = data, .aux = aux, .flags = 0},
        PlainTexts(), PlainWindowMeasure(), &globals, &view);
    EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
    return opened.HasValue() ? opened.Value() : 0;
}

// The friends window of the world at its first place.
inline void OpenTheFriendsIn(Kernel::WorldState& world)
{
    const Ui::OldWindowGlobals globals = GlobalsOfTheWorld(world);
    const Ui::OldWindowStepView view{.texts = &PlainTexts(), .measure = &PlainWindowMeasure()};
    const auto opened =
        Ui::OpenTheFriendsWindow(world.OldWindows(), Ui::FriendsWindowX, Ui::FriendsWindowY, globals, view);
    EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
}

// A chat of the hero with `members` more people and `lines` lines, at (x, y), in the world.
inline std::int32_t OpenAChatIn(Kernel::WorldState& world, std::int32_t x, std::int32_t y, std::size_t members,
                                std::size_t lines)
{
    constexpr std::array<std::string_view, 3> Others{Nandu, "Zorzal", "Hornero"};
    Ui::OldWindowManager& manager = world.OldWindows();
    const std::int32_t id = OpenAnOldWindowIn(world, Ui::ChatCase, x, y, "Charla");
    Ui::OldWindow& chat = manager.windows.at(id);
    Ui::AddTheChatToTheList(manager, id);
    EXPECT_TRUE(Ui::AddAChatMember(manager, chat, FriendHero, 0, 0, FriendHero, &PlainWindowMeasure()).HasValue());
    for (std::size_t member = 0; member < members && member < Others.size(); ++member)
        EXPECT_TRUE(Ui::AddAChatMember(manager, chat, Others[member], static_cast<std::uint8_t>(member + 1), 0,
                                       FriendHero, &PlainWindowMeasure())
                        .HasValue());
    for (std::size_t line = 0; line < lines; ++line)
        EXPECT_TRUE(Ui::AddAChatLine(manager, chat, static_cast<std::uint8_t>(line % 2), std::format("hola {}", line),
                                     3, 0, &PlainWindowMeasure())
                        .HasValue());
    return id;
}
} // namespace Client::Tests
