#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/ServerListWindow.h"
#include "Input/Key.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Widget.h"
#include "Protocol/Session/BuildConstants.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/GoldenDir.h"
#include "support/FrontEndScenes.h"
#include "support/FrontEndScripts.h"
#include "support/GuiParity.h"
#include "support/SessionPackets.h"

#include <glm/ext/vector_int4.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The front end recorded before it moves (front end Task 2): the quads of every window and layer on both screens, the
// login's and the selection's presses, and the create preview's viewport. The scripts press at points computed from
// today's layouts, so a layout that moves shows in the lines.
namespace
{
using Client::Core::PixelSize;
using Client::Input::Key;
using Client::Tests::Click;
using Client::Tests::EdgeControl;
using Client::Tests::EdgePress;
using Client::Tests::FirstCharacter;
using Client::Tests::FrontEndPress;
using Client::Tests::FrontEndScene;
using Client::Tests::FrontEndScreen;
using Client::Tests::Hover;
using Client::Tests::Middle;
using Client::Tests::RecordedCase;
using Client::Tests::Script;
using Client::Tests::SecondCharacter;
using Client::Tests::Tap;
using Client::Tests::TheServers;
using Client::Tests::Typing;
using Client::Tests::Wide;
using Client::Ui::Point;
using Client::Ui::Rect;

std::filesystem::path FrontEndData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / name;
}

constexpr std::string_view QuadsHeader =
    "The front end's quads before its 2D moved to season1 documents (front end Task 2): each state at both sizes,\n"
    "the vertices of the ported drawing and the batch it leaves. A text names itself by the string the drawer was\n"
    "given. The scene stages (<name>-stage-*) are frames drawn without a cursor, so that the batch they end with is "
    "the\n"
    "one the windows stage leaves, and their pieces (<name>/<n>) the batches each flush took.\n"
    "Task 6 removed the selection stages' pieces (selection-stage-create*/<n>): the documents flush around each "
    "window.\n"
    "Task 6 fix round 1 set the balloons-* states to the alpha blend: a real frame reaches the balloons with it (the\n"
    "messages before them), the recorded additive was the windows' stage's.\n"
    "Recorded with MU_RECORD_GUI_DATA=1 on the code of 4ee2eec7.";
constexpr std::string_view HandOffHeader =
    "The batch each state of quads.txt leaves (the hand-off alone), recorded with it.";
constexpr std::string_view RandHeader =
    "The cloth's rand() each layer's last frame took in its step and in its draw (the windows' draws take none: they\n"
    "have no random source), at both sizes.";
constexpr std::string_view LoginHeader =
    "The login's presses at 1920 x 1080 (front end Task 2): each frame's step, draw, packets and probe. The\n"
    "credentials never reach a line: the F1 01 is its length alone.\n"
    "Task 4 re-recorded `texts=`: the documents' texts, in the order they are drawn, as the ported drawer's were.";
constexpr std::string_view LoginEdgesHeader =
    "The login's edge presses at 1920 x 1080 (front end Task 2): for each control, one area pixel outside each side\n"
    "and one on each inside edge, each in a fresh scene taken to a state where the control is enabled, visible and "
    "not\n"
    "covered. The line is the release's frame.\n"
    "Task 4 re-recorded `texts=`: the documents' texts, in the order they are drawn.";
constexpr std::string_view SelectionHeader =
    "The selection's presses at 1920 x 1080 (front end Task 2): each frame's step, draw, packets and probe.\n"
    "Task 6 re-recorded `texts=` (a notice's lines, as the document breaks them); a script checked that nothing else "
    "changed.";
constexpr std::string_view SelectionEdgesHeader =
    "The selection's edge presses at 1920 x 1080 (front end Task 2): as login-edges.txt.\n"
    "Task 6 re-recorded `texts=` (a notice's lines, as the document breaks them); a script checked that nothing else "
    "changed.";
constexpr std::string_view EntriesHeader =
    "The selection's entries at 1920 x 1080 (front end Task 2): a double click on a character and the Connect\n"
    "button's click, each ending in the world loading (next=3; the F3 03 goes out in the next scene's first step).";
constexpr std::string_view PreviewHeader =
    "The create preview's viewport (x y width height) for each class on both screens (front end Task 2).";

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& line : differ)
        ADD_FAILURE() << line;
}

// The login at 1920 x 1080 from the list to the credits' close.
std::vector<std::string> TheLoginPresses()
{
    FrontEndScene scene(FrontEndScreen::Login, Wide);
    scene.Start();
    Script script(scene);
    script.Frame("entered");
    script.Receive("hello", Client::Tests::Hello());
    script.Receive("list", TheServers());
    const Client::FrontEnd::ServerListLayout groups = scene.ListLayout(2);
    for (std::size_t group = 0; group < 3; ++group)
    {
        script.Press(Hover(Middle(groups.groupButtons[group]), std::format("group {}", group)));
        script.ClickOn(groups.groupButtons[group], std::format("group {}", group));
    }
    script.ClickOn(groups.groupButtons[0], "the group of 20");
    script.ClickOn(groups.serverButtons[1], "the full server");
    script.ClickOn(*scene.Login().WindowsNow().notice.Layout().ok, "the full notice's OK");
    script.ClickOn(groups.serverButtons[0], "the server");
    script.Receive("address", Client::Tests::AddressReply("10.0.0.2", 55901));
    script.Frame("connecting");
    script.Receive("game hello", Client::Tests::GameHello(1, Client::Protocol::Session::ClientVersion));
    const Client::FrontEnd::LoginLayout login = Client::FrontEnd::LayoutLogin(scene.Area());
    script.ClickOn(login.account, "the account");
    script.Press(Typing("user0001", "the account's text"));
    script.Press(Tap(Key::Tab, "Tab to the password"));
    script.ClickOn(login.password, "the password");
    script.Press(Typing("pass0002", "the password's text"));
    script.Press(Tap(Key::Enter, "Enter sends the login"));
    script.Receive("rejected", Client::Tests::LoginResult(0));
    script.ClickOn(*scene.Login().WindowsNow().notice.Layout().ok, "the rejected notice's OK");
    script.Press(Tap(Key::Tab, "Tab again"));
    script.ClickOn(login.cancel, "Cancel");
    script.Frame("restarting");
    script.Receive("hello again", Client::Tests::Hello());
    script.Receive("list again", TheServers());
    const Client::Ui::MenuBarLayout bar = Client::Ui::LayoutMenuBar(scene.Area());
    script.ClickOn(bar.menu, "Menu");
    const Client::FrontEnd::EscapeWindowLayout escape =
        Client::FrontEnd::LayoutEscapeWindow(scene.Area(), 6, scene.BufferHeight(Client::Tests::EscapeLineSlot));
    script.ClickOn(escape.buttons[2], "the Esc window's options");
    script.Press(Tap(Key::Escape, "Esc closes the panel"));
    // The options button closed the Esc window: Menu opens it again for the close button.
    script.ClickOn(bar.menu, "Menu again");
    script.ClickOn(escape.buttons[3], "the Esc window's close");
    script.ClickOn(bar.credit, "Credit");
    for (int frame = 0; frame < 3; ++frame)
        script.Frame(std::format("credits {}", frame));
    const Client::Render::CanvasTransform center =
        Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Center);
    FrontEndPress closeCredits =
        Click(Middle(Client::FrontEnd::LayoutCredits(center.area).close), "the credits' close");
    closeCredits.canvas = Client::Render::Canvas::Center;
    script.Press(closeCredits);
    script.Press(Tap(Key::Escape, "Esc opens the Esc window"));
    script.Press(Tap(Key::Escape, "Esc closes it"));
    return script.Lines();
}

// A press that comes with the reply that opens its window: the window takes it before its first draw, at the box the
// original lays it out in (Review Focus 3 of the plan).
std::vector<std::string> TheLoginPressesBeforeADraw()
{
    std::vector<std::string> lines;
    const auto join = [&lines](std::vector<std::string> more)
    {
        for (std::string& line : more)
            lines.push_back(std::move(line));
    };
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheFirstFrame(scene);
        static_cast<void>(scene.Receive("hello", Client::Tests::Hello()));
        const Rect group = scene.ListLayout(2).groupButtons[0];
        join(scene.ReceiveAndPress("the list and a press on the first group", TheServers(), Click(Middle(group), "")));
    }
    {
        // The notice's OK is where a scene that drew it has it: the second scene takes the press there. One host lives
        // at a time, so the first scene ends before the second begins.
        const Rect ok = [&]
        {
            FrontEndScene probe(FrontEndScreen::Login, Wide);
            Client::Tests::AtTheRejection(probe);
            return *probe.Login().WindowsNow().notice.Layout().ok;
        }();
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheTypedAccount(scene);
        static_cast<void>(scene.Play(Tap(Key::Enter, "Enter sends the login")));
        join(scene.ReceiveAndPress("the rejection and a press on its OK", Client::Tests::LoginResult(0),
                                   Click(Middle(ok), "")));
    }
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheGroup(scene);
        scene.Run("the group");
        static_cast<void>(scene.Play(Click(Middle(scene.ListLayout(2).serverButtons[0]), "the server")));
        static_cast<void>(scene.Receive("address", Client::Tests::AddressReply("10.0.0.2", 55901)));
        scene.Run("connecting");
        const Rect password = Client::FrontEnd::LayoutLogin(scene.Area()).password;
        join(scene.ReceiveAndPress("the game hello and a press on the password",
                                   Client::Tests::GameHello(1, Client::Protocol::Session::ClientVersion),
                                   Click(Middle(password), "")));
    }
    return lines;
}

void EnterTheSelection(FrontEndScene& scene, Script& script)
{
    scene.Servers().LogIn();
    scene.Start();
    script.Frame("before the list");
    script.Receive("list", Client::Tests::CharacterListBytes(Client::Tests::TwoCharacters(), 2, 0x1f));
    script.Frame("settling");
}

// The selection at 1920 x 1080 from before its list to the other server.
std::vector<std::string> TheSelectionPresses()
{
    FrontEndScene scene(FrontEndScreen::Selection, Wide);
    Script script(scene);
    EnterTheSelection(scene, script);
    const Client::FrontEnd::SelectionBarLayout bar = Client::FrontEnd::LayoutSelectionBar(scene.Area());
    script.Press(Hover(FirstCharacter, "the first character"));
    script.Press(Click(FirstCharacter, "the first character"));
    script.Press(Click(SecondCharacter, "the second character"));
    script.Press(Click({FirstCharacter.x, Middle(bar.bar).y}, "the bar under a character"));
    script.ClickOn(bar.create, "Create");
    const Client::FrontEnd::CreateWindowLayout create = Client::FrontEnd::LayoutCreateWindow(scene.Area(), 0);
    for (std::size_t characterClass = 0; characterClass < create.classes.size(); ++characterClass)
        script.ClickOn(create.classes[characterClass], std::format("class {}", characterClass));
    script.Press(Typing("newchar1", "the new name"));
    script.ClickOn(create.ok, "the create window's OK");
    script.Receive("created", Client::Tests::CreatedReply(1));
    script.ClickOn(bar.create, "Create again");
    script.ClickOn(create.cancel, "Cancel");
    script.Press(Click(FirstCharacter, "the character to delete"));
    script.ClickOn(bar.remove, "Delete");
    script.ClickOn(*scene.Selection().WindowsNow().notice.Layout().ok, "the confirmation's OK");
    script.Press(Typing("1234567", "the deletion code"));
    script.ClickOn(*scene.Selection().WindowsNow().notice.Layout().ok, "the code notice's OK");
    script.Receive("deleted", Client::Tests::Bytes({0xC1, 0x05, 0xF3, 0x02, 0x01}));
    script.ClickOn(*scene.Selection().WindowsNow().notice.Layout().ok, "the deleted notice's OK");
    script.ClickOn(bar.menu, "Menu");
    const Client::FrontEnd::EscapeWindowLayout escape =
        Client::FrontEnd::LayoutEscapeWindow(scene.Area(), 10, scene.BufferHeight(Client::Tests::EscapeLineSlot));
    script.ClickOn(escape.buttons[1], "another server");
    script.Frame("the other server");
    return script.Lines();
}

// The selection's list arriving with a press: the bar and the characters take it before their first draw.
std::vector<std::string> TheSelectionPressesBeforeADraw()
{
    std::vector<std::string> lines;
    for (const Point at : {Middle(Client::FrontEnd::LayoutSelectionBar(
                                      Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Scene).area)
                                      .create),
                           FirstCharacter})
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide);
        scene.Servers().LogIn();
        scene.Start();
        scene.Run("before the list");
        for (std::string& line : scene.ReceiveAndPress(
                 "the list and a press", Client::Tests::CharacterListBytes(Client::Tests::TwoCharacters(), 2, 0x1f),
                 Click(at, "")))
            lines.push_back(std::move(line));
    }
    return lines;
}

// A fresh list and the character's double click, and the Connect button's click: each ends in the world loading.
std::vector<std::string> TheSelectionEntries()
{
    std::vector<std::string> lines;
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide);
        Script script(scene);
        EnterTheSelection(scene, script);
        for (std::string& line : scene.DoubleClick(FirstCharacter, "the double click"))
            script.Add(std::move(line));
        script.Frame("after the double click");
        lines = script.Lines();
    }
    FrontEndScene scene(FrontEndScreen::Selection, Wide);
    Script script(scene);
    EnterTheSelection(scene, script);
    const Client::FrontEnd::SelectionBarLayout bar = Client::FrontEnd::LayoutSelectionBar(scene.Area());
    script.Press(Click(FirstCharacter, "the first character"));
    script.ClickOn(bar.connect, "Connect");
    script.Frame("after Connect");
    for (std::string& line : script.Lines())
        lines.push_back(std::move(line));
    return lines;
}

// Each control's edge presses run once: the recording's tests and the one that tells inside from outside share them.
struct EdgeRun
{
    EdgeControl control;
    std::vector<EdgePress> presses;
};

std::vector<EdgeRun> RunTheEdges(const std::vector<EdgeControl>& controls)
{
    std::vector<EdgeRun> runs;
    for (const EdgeControl& control : controls)
        runs.push_back({control, Client::Tests::EdgePressesOf(control)});
    return runs;
}

const std::vector<EdgeRun>& LoginEdges()
{
    static const std::vector<EdgeRun> runs = RunTheEdges(Client::Tests::LoginEdgeControls());
    return runs;
}

const std::vector<EdgeRun>& SelectionEdges()
{
    static const std::vector<EdgeRun> runs = RunTheEdges(Client::Tests::SelectionEdgeControls());
    return runs;
}

std::vector<std::string> EdgeLines(const std::vector<EdgeRun>& runs)
{
    std::vector<std::string> lines;
    for (const EdgeRun& run : runs)
    {
        for (const EdgePress& press : run.presses)
            lines.push_back(std::format("edge {} {}: {}", run.control.name, press.where, press.line));
    }
    return lines;
}

void ExpectEachInsideToDifferFromEachOutside(const std::vector<EdgeRun>& runs)
{
    for (const EdgeRun& run : runs)
    {
        ASSERT_EQ(run.presses.size(), 8u) << run.control.name;
        for (const EdgePress& inside : run.presses)
        {
            if (!inside.inside)
                continue;
            for (const EdgePress& outside : run.presses)
            {
                if (outside.inside)
                    continue;
                EXPECT_NE(Client::Tests::WithoutTheLabel(inside.line), Client::Tests::WithoutTheLabel(outside.line))
                    << run.control.name << ": a press on " << inside.where << " and one " << outside.where
                    << " give the same frame, so the press cannot tell inside from outside";
            }
        }
    }
}

// A layer of the login's or the selection's scene frames (the first frame and the stages), whose windows and texts are
// the documents'.
bool IsADocumentsScene(std::string_view name)
{
    return name.starts_with("login-first-frame") || name.starts_with("login-stage-") ||
           name.starts_with("selection-stage-");
}

// A state of the `group`'s windows, drawn by the documents.
bool IsAStateOf(Client::Tests::FrontEndScreen group, std::string_view name)
{
    const auto states = Client::Tests::FrontEndStates();
    return std::ranges::any_of(states, [name, group](const Client::Tests::FrontEndState& state)
                               { return state.name == name && state.group == group; });
}

Client::Tests::SceneLayers DrawnEverywhere(std::vector<std::string>& rands)
{
    const Client::Tables::GameData data = Client::Tables::LoadGameData(Client::Tests::RepoDataDir()).Value();
    Client::Tests::SceneLayers drawn;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (const Client::Tests::FrontEndState& state : Client::Tests::FrontEndStates())
            drawn.cases.push_back(Client::Tests::DrawnState(state, screen, data));
        Client::Tests::SceneLayers layers = Client::Tests::DrawnSceneLayers(screen);
        for (RecordedCase& layer : layers.cases)
            drawn.cases.push_back(std::move(layer));
        for (std::string& line : layers.rands)
            rands.push_back(std::move(line));
    }
    return drawn;
}

std::vector<std::string> Joined(std::vector<std::string> first, std::vector<std::string> second)
{
    for (std::string& line : second)
        first.push_back(std::move(line));
    return first;
}
} // namespace

// A window's documents are loaded while their models still have their first values, the boxes the game sizes 0.
TEST(FrontEndScenesTest, EnteringTheLoginAndTheSelectionLogsNoWarning)
{
    for (const FrontEndScreen screen : {FrontEndScreen::Login, FrontEndScreen::Selection})
    {
        FrontEndScene scene(screen, Wide);
        scene.Start();
        scene.Run("first");
        scene.Run("second");

        Client::Tests::ExpectNoWarning(scene.GuiLog());
    }
}

TEST(FrontEndScenesTest, TheLoginPressesReplay)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(
        FrontEndData("login-presses.txt"), Joined(TheLoginPresses(), TheLoginPressesBeforeADraw()), LoginHeader));
}

TEST(FrontEndScenesTest, TheLoginEdgePressesReplay)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(FrontEndData("login-edges.txt"), EdgeLines(LoginEdges()), LoginEdgesHeader));
}

TEST(FrontEndScenesTest, TheSelectionPressesReplay)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(FrontEndData("selection-presses.txt"),
                                                      Joined(TheSelectionPresses(), TheSelectionPressesBeforeADraw()),
                                                      SelectionHeader));
}

TEST(FrontEndScenesTest, TheSelectionEdgePressesReplay)
{
    ExpectNoDifference(Client::Tests::CompareOrRecord(FrontEndData("selection-edges.txt"), EdgeLines(SelectionEdges()),
                                                      SelectionEdgesHeader));
}

TEST(FrontEndScenesTest, TheSelectionEntriesReplay)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(FrontEndData("selection-entries.txt"), TheSelectionEntries(), EntriesHeader));
}

TEST(FrontEndScenesTest, ALoginPressInsideAControlDiffersFromOneOutside)
{
    ExpectEachInsideToDifferFromEachOutside(LoginEdges());
}

TEST(FrontEndScenesTest, ASelectionPressInsideAControlDiffersFromOneOutside)
{
    ExpectEachInsideToDifferFromEachOutside(SelectionEdges());
}

TEST(FrontEndScenesTest, EveryControlOfTheFrontEndHasItsEdgesPressed)
{
    std::vector<std::string> names;
    for (const EdgeRun& run : LoginEdges())
        names.push_back(run.control.name);
    for (const EdgeRun& run : SelectionEdges())
        names.push_back(run.control.name);
    // The brief's list: the fields, the login's OK and Cancel, each server button, the notice's OK, the Esc window's
    // buttons, the credits' close, the groups, Credit, Menu, and the selection's bar and the create window's buttons.
    for (const std::string_view name : {"the account field",
                                        "the password field",
                                        "the login's OK",
                                        "the login's Cancel",
                                        "server 0",
                                        "server 1",
                                        "the full server's notice OK",
                                        "the Esc window's button 3",
                                        "the credits' close",
                                        "group 0",
                                        "group 2",
                                        "Credit",
                                        "Menu",
                                        "Create",
                                        "Connect",
                                        "Delete",
                                        "class 4",
                                        "the create window's OK",
                                        "the create window's Cancel",
                                        "the deletion's notice OK"})
        EXPECT_NE(std::ranges::find(names, std::string(name)), names.end()) << name;
}

TEST(FrontEndScenesTest, ThePressesKeepTheCredentialsOutOfTheLines)
{
    std::vector<std::string> lines = Joined(TheLoginPresses(), TheLoginPressesBeforeADraw());
    lines = Joined(std::move(lines), EdgeLines(LoginEdges()));
    for (const std::string& line : lines)
    {
        EXPECT_EQ(line.find("user0001"), std::string::npos) << line;
        EXPECT_EQ(line.find("pass0002"), std::string::npos) << line;
    }
    // The login did go out, as its length alone.
    EXPECT_TRUE(std::ranges::any_of(lines, [](const std::string& line)
                                    { return line.find(" login[49]") != std::string::npos; }));
}

// Where each quad of a recorded case is drawn from: its texture's name.
std::vector<std::string> TexturesOf(const std::vector<RecordedCase>& cases, std::string_view name, PixelSize screen)
{
    std::vector<std::string> textures;
    for (const RecordedCase& recorded : cases)
    {
        if (recorded.name != name || recorded.screen != screen)
            continue;
        for (const Client::Tests::DrawnVertex& vertex : recorded.vertices)
            textures.push_back(vertex.texture);
    }
    return textures;
}

bool Contains(const std::vector<std::string>& textures, std::string_view texture)
{
    return std::ranges::find(textures, std::string(texture)) != textures.end();
}

TEST(FrontEndScenesTest, EveryRecordedTextNamesItsLetters)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FrontEndData("quads.txt"));
    std::size_t texts = 0;
    for (const RecordedCase& recorded : quads)
    {
        for (const Client::Tests::DrawnVertex& vertex : recorded.vertices)
        {
            if (!vertex.texture.starts_with("text "))
                continue;
            ++texts;
            EXPECT_NE(vertex.texture, "text \"\"") << recorded.name;
            EXPECT_EQ(vertex.texture.find("\\xff"), std::string::npos) << recorded.name << ": " << vertex.texture;
        }
    }
    EXPECT_GT(texts, 1000u);
}

TEST(FrontEndScenesTest, TheRecordedTextsAreTheStringsTheWindowsDrew)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FrontEndData("quads.txt"));
    // A notice's centred, boxed line, the bottom texts, a balloon's rank spilling into the class's line, and the
    // edit's scrolled text.
    EXPECT_TRUE(Contains(TexturesOf(quads, "notice-server-full", {1024, 768}),
                         "text \"Servidor esta cheio - MuLords Power ^^\""));
    const std::vector<std::string> bottom = TexturesOf(quads, "login-first-frame", Wide);
    EXPECT_TRUE(Contains(bottom, "text \"Version 0.0.0\""));
    EXPECT_TRUE(Contains(bottom, "text \"Todos los derechos reservados\""));
    EXPECT_TRUE(
        Contains(TexturesOf(quads, "balloons-spilling-rank", Wide), "text \"(Guild Master ofSoul Master 107\""));
    // The account of 10 letters 30 columns wide shows from its sixth (at 1920 x 1080, from its second).
    EXPECT_TRUE(Contains(TexturesOf(quads, "login-long-account", {1024, 768}), "text \"WWWWW\""));
    EXPECT_TRUE(Contains(TexturesOf(quads, "login-long-account", Wide), "text \"WWWWWWWWW\""));
}

TEST(FrontEndScenesTest, AnotherStringInTheSameBoxIsNotTheRecordedNotice)
{
    const Client::Tables::GameData data = Client::Tables::LoadGameData(Client::Tests::RepoDataDir()).Value();
    constexpr std::string_view Recorded = "Servidor esta cheio - MuLords Power ^^";
    std::size_t index = 0;
    while (index < Client::Tables::TextCount && data.text->Text(index).value_or("") != Recorded)
        ++index;
    ASSERT_LT(index, Client::Tables::TextCount);
    Client::Tables::GameData changed = data;
    changed.text = Client::Tests::TextsWith(data, {{index, std::string(Recorded.size(), 'x')}});
    const auto states = Client::Tests::FrontEndStates();
    const auto state = std::ranges::find(states, "notice-server-full", &Client::Tests::FrontEndState::name);
    ASSERT_NE(state, states.end());

    const RecordedCase same = Client::Tests::DrawnState(*state, {1024, 768}, data);
    const RecordedCase other = Client::Tests::DrawnState(*state, {1024, 768}, changed);

    // The notice's box is as wide in both: only the string differs, and the vertices say so.
    EXPECT_EQ(same.vertices.size(), other.vertices.size());
    EXPECT_NE(same.vertices, other.vertices);
}

TEST(FrontEndScenesTest, ALoadingSceneIsBuiltWhenAskedFor)
{
    for (const FrontEndScreen screen : {FrontEndScreen::Loading, FrontEndScreen::WorldLoading})
    {
        FrontEndScene scene(screen, Wide);
        scene.Start();
        scene.DrawOnly();
        EXPECT_FALSE(scene.Layer("loading").vertices.empty());
    }
}

// The scenes run on synthetic textures (WriteTextureSet), not the art: the layouts that read a buffer's size take
// these. Tasks 4 and 6 lay their documents out with the same sizes, or the recorded presses do not land.
TEST(FrontEndScenesTest, TheScenesAreLaidOutOnTheSyntheticBuffers)
{
    FrontEndScene scene(FrontEndScreen::Login, Wide);
    scene.Start();
    // The synthetic images (4 x 4 for an OZT) sit in buffers 16 high: the Esc window's lines are 16 high (the art's are
    // not) and the list's description line takes 16 as its height.
    constexpr int SyntheticBufferHeight = 16;
    EXPECT_EQ(scene.BufferHeight(Client::Tests::EscapeLineSlot), SyntheticBufferHeight);
    EXPECT_EQ(scene.BufferHeight(Client::Tests::DescriptionLineSlot), SyntheticBufferHeight);
}

TEST(FrontEndScenesTest, ThePreviewViewportsReplay)
{
    std::vector<std::string> lines;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (std::string& line : Client::Tests::PreviewViewports(screen))
            lines.push_back(std::move(line));
    }
    ExpectNoDifference(Client::Tests::CompareOrRecord(FrontEndData("preview.txt"), lines, PreviewHeader));
}

TEST(FrontEndScenesTest, TheRandCountsReplay)
{
    std::vector<std::string> rands;
    static_cast<void>(DrawnEverywhere(rands));
    ExpectNoDifference(Client::Tests::CompareOrRecord(FrontEndData("rand.txt"), rands, RandHeader));
}

TEST(FrontEndScenesTest, TheRecordedQuadsAreTodays)
{
    std::vector<std::string> rands;
    const std::vector<RecordedCase> drawn = DrawnEverywhere(rands).cases;
    if (Client::Tests::RecordingGuiData())
    {
        Client::Tests::WriteRecordedCases(FrontEndData("quads.txt"), drawn, QuadsHeader);
        std::vector<RecordedCase> leaves = drawn;
        for (RecordedCase& recorded : leaves)
            recorded.vertices.clear();
        Client::Tests::WriteRecordedCases(FrontEndData("handoff.txt"), leaves, HandOffHeader);
        Client::Tests::FailBecauseRecorded(FrontEndData("quads.txt"));
        return;
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FrontEndData("quads.txt"));
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(FrontEndData("handoff.txt"));
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        const std::string& name = drawn[index].name;
        if (IsADocumentsScene(name))
        {
            // The login's and the selection's texts and windows are the documents' now: the scene's batch holds none of
            // what the recording has, which the documents' tests compare (test_season1_login). What the batch hands to
            // the next ported piece is still the recorded one.
            EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
            continue;
        }
        if (IsAStateOf(Client::Tests::FrontEndScreen::Login, name) ||
            IsAStateOf(Client::Tests::FrontEndScreen::Selection, name))
        {
            // A state drawn by the documents leaves their list, not a batch: its vertices are compared with the texts'
            // letters as their boxes hold them, and the hand-off is the scene's.
            // The balloons' centered lines are cut at both sides of their box: their letters are a piece of the text.
            Client::Tests::ExpectTheSameVerticesAsTheRecordedTexts(drawn[index].vertices, quads[index].vertices,
                                                                   Client::Tests::ShownLettersOf(name));
            continue;
        }
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}

// A skin whose OK button is 40 area pixels to the right of the game's (tests/gui/data/skins/movida): a press at the
// OK's place in the game's skin sends the login (the login packet); in this one only a press 40 pixels to the right
// does.
TEST(FrontEndScenesTest, AMovedButtonMovesItsClick)
{
    const auto sent = [](const std::string& skin, int movedBy)
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide, skin);
        Client::Tests::AtTheTypedAccount(scene);
        Rect ok = Client::FrontEnd::LayoutLogin(scene.Area()).ok;
        ok.x += movedBy;
        const std::vector<std::string> lines = scene.Play(Click(Middle(ok), "OK"));
        return std::ranges::any_of(lines, [](const std::string& line)
                                   { return line.find("sent login") != std::string::npos; });
    };

    EXPECT_TRUE(sent("season1", 0));
    EXPECT_FALSE(sent("movida", 0));
    EXPECT_TRUE(sent("movida", 40));
}

// The letters of each text the documents drew in the scene's last frame, in the order they were drawn.
std::vector<std::string> LettersOfTheFrame(FrontEndScene& scene)
{
    const Client::Tests::RecordedCase drawn = scene.GuiTexts("frame");
    std::vector<std::string> letters;
    for (std::size_t index = 0; index < drawn.vertices.size(); index += 6)
    {
        letters.push_back(drawn.vertices[index].texture);
    }
    return letters;
}

// The windows go in NewUi::DrawOrder, the one with the focus last (F6): the Esc window's texts come after the list's,
// and the full server's notice is the focused window.
TEST(FrontEndScenesTest, TheWindowsAreDrawnInTheirOrder)
{
    const auto before = [](const std::string& line, std::string_view first, std::string_view second)
    {
        const std::size_t one = line.find(first);
        const std::size_t other = line.find(second);
        return one != std::string::npos && other != std::string::npos && one < other;
    };
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheLoginEscapeWindow(scene);
        const std::string line = scene.FrameLine("escape");
        EXPECT_NE(line.find("ui=escape* bar list"), std::string::npos) << line;
        EXPECT_TRUE(before(line, "Mu Baires 3 server|", "Opciones|")) << line;
    }
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheFullServerNotice(scene);
        const std::string line = scene.FrameLine("notice");
        EXPECT_NE(line.find("ui=notice*"), std::string::npos) << line;
        // The documents' own list: the focused notice's text goes after the list's and the bar's.
        const std::vector<std::string> letters = LettersOfTheFrame(scene);
        const auto at = [&letters](std::string_view text)
        {
            return std::ranges::find_if(letters, [text](const std::string& one)
                                        { return one.starts_with(std::format("text \"{}", text)); });
        };
        ASSERT_NE(at("Servidor esta cheio"), letters.end());
        ASSERT_NE(at("Mu Baires 3-2 Firewall"), letters.end());
        EXPECT_LT(at("Mu Baires 3-2 Firewall"), at("Servidor esta cheio"));
        EXPECT_LT(at("Version 0.0.0"), at("Mu Baires 3-2 Firewall"));
    }
    {
        // The options panel opened from the Esc window is above the list: its letters come after the list's.
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        Client::Tests::AtTheLoginEscapeWindow(scene);
        const Client::FrontEnd::EscapeWindowLayout escape =
            Client::FrontEnd::LayoutEscapeWindow(scene.Area(), 6, scene.BufferHeight(Client::Tests::EscapeLineSlot));
        static_cast<void>(scene.Play(Click(Middle(escape.buttons[2]), "the Esc window's options")));
        static_cast<void>(scene.FrameLine("options"));
        const std::vector<std::string> letters = LettersOfTheFrame(scene);
        const auto at = [&letters](std::string_view text)
        {
            return std::ranges::find_if(letters, [text](const std::string& one)
                                        { return one.starts_with(std::format("text \"{}", text)); });
        };
        ASSERT_NE(at("Alianca"), letters.end());
        ASSERT_NE(at("Opciones"), letters.end());
        EXPECT_LT(at("Version 0.0.0"), at("Alianca"));
        EXPECT_LT(at("Alianca"), at("Opciones"));
        EXPECT_EQ(letters.back(), "text \"Cancelar\"");
    }
}

// A document that does not open leaves each window its original box, and the login plays as before (F20): the press at
// the original OK's place sends the login.
TEST(FrontEndScenesTest, ALoginDocumentThatDoesNotOpenUsesTheOriginalBoxes)
{
    FrontEndScene scene(FrontEndScreen::Login, Wide, "rota-entrada");
    Client::Tests::AtTheTypedAccount(scene);
    const Rect ok = Client::FrontEnd::LayoutLogin(scene.Area()).ok;
    const std::vector<std::string> lines = scene.Play(Click(Middle(ok), "OK"));
    EXPECT_TRUE(std::ranges::any_of(lines, [](const std::string& line)
                                    { return line.find("sent login") != std::string::npos; }));
}

namespace
{
// The create window with a skin (front end Task 6): the scene's frames after the click on Create.
struct CreateWindowWith
{
    glm::ivec4 viewport{};
    // The left edge, on screen, of the window's strip.
    float stripLeft = 0.0f;
};

// The left edge of the create window's strip (454 area pixels wide, black 143 / 255), not the bar's boxes.
float TheStripsLeft(const Client::Tests::RecordedCase& drawn, float magnification)
{
    float left = 0.0f;
    for (std::size_t index = 0; index + 6 <= drawn.vertices.size(); index += 6)
    {
        const Client::Tests::DrawnVertex& vertex = drawn.vertices[index];
        if (!vertex.texture.empty())
            continue;
        float x0 = std::bit_cast<float>(vertex.bits[0]);
        float x1 = x0;
        for (std::size_t corner = 1; corner < 6; ++corner)
        {
            const float x = std::bit_cast<float>(drawn.vertices[index + corner].bits[0]);
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
        }
        // The tint of the attributes' box and the strip (143 / 255), not the base's darkening of the whole screen.
        const bool black = std::bit_cast<float>(vertex.color[0]) == 0.0f &&
                           std::fabs(std::bit_cast<float>(vertex.color[3]) - 0.56078434f) < 0.001f;
        if (black && std::fabs((x1 - x0) - 454.0f * magnification) < 1.0f)
            left = x0;
    }
    return left;
}

CreateWindowWith TheCreateWindowWith(const std::string& skin)
{
    CreateWindowWith window;
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide, skin);
        Client::Tests::AtTheCreateWindow(scene);
        scene.Run("the create window");
        scene.Run("the create window again");
        window.viewport = scene.LastModelViewport();
        window.stripLeft =
            TheStripsLeft(scene.GuiQuads("the create window"),
                          Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Scene).magnification);
    }
    return window;
}

// Whether a press at the OK of the create window, `movedBy` area pixels to the right of season1's, is taken (the empty
// name opens its notice).
bool TheOkTakesThePressAt(const std::string& skin, int movedBy)
{
    FrontEndScene scene(FrontEndScreen::Selection, Wide, skin);
    Client::Tests::AtTheCreateWindow(scene);
    scene.Run("the create window");
    scene.Run("the create window again");
    Rect ok = Client::FrontEnd::LayoutCreateWindow(scene.Area(), 0).ok;
    ok.x += movedBy;
    static_cast<void>(scene.Play(Click(Middle(ok), "the create window's OK")));
    return scene.Selection().WindowsNow().notice.IsOpen();
}
} // namespace

// A skin whose create window is 30 area pixels to the right of the game's (tests/gui/data/skins/movida/crear.rml): the
// viewport the 3D pass is drawn in moves with the document's zone `vista`, 30 area pixels times the magnification on
// screen, its size does not change, the window's art moves with it and so does the OK's press.
TEST(FrontEndScenesTest, AMovedPreviewMovesItsThreeDAndTheWindowsArtWithIt)
{
    const CreateWindowWith own = TheCreateWindowWith("season1");
    const CreateWindowWith moved = TheCreateWindowWith("movida");
    const float magnification =
        Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Scene).magnification;

    ASSERT_GT(own.viewport.z, 0);
    EXPECT_NEAR(moved.viewport.x - own.viewport.x, 30.0f * magnification, 1.0f);
    EXPECT_EQ(moved.viewport.y, own.viewport.y);
    EXPECT_EQ(moved.viewport.z, own.viewport.z);
    EXPECT_EQ(moved.viewport.w, own.viewport.w);
    EXPECT_GT(own.stripLeft, 0.0f);
    EXPECT_NEAR(moved.stripLeft - own.stripLeft, 30.0f * magnification, 1.0f);

    EXPECT_TRUE(TheOkTakesThePressAt("season1", 0));
    EXPECT_FALSE(TheOkTakesThePressAt("movida", 0));
    EXPECT_TRUE(TheOkTakesThePressAt("movida", 30));
}

// The preview reads this frame's `vista`: a window the click opened draws its 3D in the moved box on its first frame,
// not at the original's box for one frame (plan call 3: the window is filled and shown before the 3D, drawn after it).
TEST(FrontEndScenesTest, AMovedPreviewIsInItsPlaceOnTheFirstFrameOfAnOpening)
{
    const auto firstViewport = [](const std::string& skin)
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide, skin);
        // The click's last frame opens the window and draws it: its first frame.
        Client::Tests::AtTheCreateWindow(scene);
        return scene.LastModelViewport();
    };
    const glm::ivec4 own = firstViewport("season1");
    const glm::ivec4 moved = firstViewport("movida");
    const float magnification =
        Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Scene).magnification;
    ASSERT_GT(own.z, 0);
    EXPECT_NEAR(moved.x - own.x, 30.0f * magnification, 1.0f);
}

// The bar's zone, as its Bounds did, stops the pick: with a character chosen, a press one area pixel inside the bar's
// rectangle (its top row) leaves the choice where it was, and one pixel above it, over nobody, clears it.
TEST(FrontEndScenesTest, ThePickStopsAtTheBarsZone)
{
    const auto chosenAfterPressingAt = [](int rowFromTheTop)
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide);
        Client::Tests::AtAChosenCharacter(scene);
        EXPECT_NE(scene.Servers().session.ChosenCharacter(), nullptr);
        const Rect bar = Client::FrontEnd::LayoutSelectionBar(scene.Area()).bar;
        static_cast<void>(scene.Play(Click(Point{bar.x + bar.width / 2, bar.y + rowFromTheTop}, "on the bar's edge")));
        return scene.Servers().session.ChosenCharacter() != nullptr;
    };

    EXPECT_TRUE(chosenAfterPressingAt(0));
    EXPECT_FALSE(chosenAfterPressingAt(-1));
}

// What the sprites' batch holds when the create preview's 3D pass is made (the last flush of the models in the frame,
// the cursor draws with it next) is what the ported base left.
TEST(FrontEndScenesTest, TheNextPortedPieceGetsTheSameState)
{
    const std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(FrontEndData("handoff.txt"));
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const auto base = std::ranges::find_if(handOffs, [&](const RecordedCase& one)
                                               { return one.name == "create-base" && one.screen == screen; });
        ASSERT_NE(base, handOffs.end());
        FrontEndScene scene(FrontEndScreen::Selection, screen);
        Client::Tests::AtTheCreateWindow(scene);
        scene.Run("the create window");
        const std::vector<Client::Tests::BatchHandOff>& atTheModels = scene.HandOffsAtTheModelFlushes();
        ASSERT_FALSE(atTheModels.empty()) << screen.width << " x " << screen.height;
        EXPECT_EQ(atTheModels.back(), base->handOff) << screen.width << " x " << screen.height;
    }
}

// The balloons' document draws in alpha whatever it comes into (the blend is not in the document's contract, front end
// Task 6 fix 1): that is the batch a real frame reaches them with, the messages before them leave. At every selection
// state, the frame's first document (the balloons'), a frame with no messages among them, begins on an Alpha batch.
TEST(FrontEndScenesTest, TheBalloonsComeIntoTheSelectionsFramesWithTheAlphaBlend)
{
    using SetUpFunction = void (*)(FrontEndScene&);
    struct State
    {
        const char* name;
        SetUpFunction setup;
    };
    const std::array<State, 5> states{{{"the list", Client::Tests::AtTheSelection},
                                       {"a chosen character", Client::Tests::AtAChosenCharacter},
                                       {"the create window", Client::Tests::AtTheCreateWindow},
                                       {"the deletion's notice", Client::Tests::AtTheDeletionNotice},
                                       {"the Esc window", Client::Tests::AtTheSelectionEscapeWindow}}};
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (const State& state : states)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            FrontEndScene scene(FrontEndScreen::Selection, screen);
            state.setup(scene);
            for (const char* frame : {"a frame", "another frame"})
            {
                scene.Run(frame);
                const std::optional<Client::Tests::BatchHandOff> intoTheBalloons = scene.HandOffAtTheFirstGuiFlush();
                ASSERT_TRUE(intoTheBalloons.has_value()) << frame;
                EXPECT_EQ(intoTheBalloons->blend, Client::Render::BlendMode::Alpha) << frame;
            }
        }
    }
}

// The notice before the list (the session fails before F3 00) is drawn alone, as the ported scene drew it: the letters
// of the frame, joined, are the recorded state's text, and not a letter more (no bar, balloon or window text is drawn
// with it).
TEST(FrontEndScenesTest, TheNoticeBeforeTheListDraws)
{
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(FrontEndData("quads.txt"));
    const auto recorded =
        std::ranges::find_if(quads, [](const RecordedCase& one)
                             { return one.name == "selection-stage-notice-before-the-list" && one.screen == Wide; });
    ASSERT_NE(recorded, quads.end());
    FrontEndScene scene(FrontEndScreen::Selection, Wide);
    Client::Tests::AtTheNoticeBeforeTheList(scene);
    const std::vector<std::string> letters = LettersOfTheFrame(scene);

    ASSERT_FALSE(letters.empty());
    constexpr std::string_view Prefix = "text \"";
    const auto textOf = [&](std::string_view named) -> std::string
    {
        EXPECT_TRUE(named.starts_with(Prefix) && named.ends_with('"')) << named;
        return std::string(named.substr(Prefix.size(), named.size() - Prefix.size() - 1));
    };
    // The recording names each tile of a text by the whole text: the texts, one after the other, once each.
    std::string recordedText;
    std::string previous;
    for (const Client::Tests::DrawnVertex& vertex : recorded->vertices)
    {
        if (!vertex.texture.starts_with(Prefix))
            continue;
        const std::string text = textOf(vertex.texture);
        if (text != previous)
            recordedText += text;
        previous = text;
    }
    std::string drawnText;
    for (const std::string& drawn : letters)
        drawnText += textOf(drawn);

    EXPECT_FALSE(recordedText.empty());
    EXPECT_EQ(drawnText, recordedText);
    EXPECT_TRUE(scene.DocumentOpen("aviso"));
    EXPECT_TRUE(scene.Selection().WindowsNow().notice.IsOpen());
}
