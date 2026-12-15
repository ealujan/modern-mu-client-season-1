#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/ServerListWindow.h"
#include "Input/Key.h"
#include "Protocol/Session/ServerList.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Widget.h"
#include "Protocol/Session/BuildConstants.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/Bytes.h"
#include "support/CharacterPackets.h"
#include "support/GoldenDir.h"
#include "support/FrontEndScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SessionPackets.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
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
using Client::Tests::FrontEndPress;
using Client::Tests::FrontEndScene;
using Client::Tests::FrontEndScreen;
using Client::Tests::Gesture;
using Client::Tests::RecordedCase;
using Client::Ui::Point;
using Client::Ui::Rect;

constexpr PixelSize Wide{1920, 1080};

std::filesystem::path FrontEndData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / name;
}

constexpr std::string_view QuadsHeader =
    "The front end's quads before its 2D moved to season1 documents (front end Task 2): each state at both sizes,\n"
    "the vertices of the ported drawing and the batch it leaves. A text names itself by the letters it shows.\n"
    "Recorded with MU_RECORD_GUI_DATA=1 on the code of 4ee2eec7.";
constexpr std::string_view HandOffHeader =
    "The batch each state of quads.txt leaves (the hand-off alone), recorded with it.";
constexpr std::string_view LoginHeader =
    "The login's presses at 1920 x 1080 (front end Task 2): each frame's step, draw, packets and probe. The\n"
    "credentials never reach a line: the F1 01 is its length alone.";
constexpr std::string_view SelectionHeader =
    "The selection's presses at 1920 x 1080 (front end Task 2): each frame's step, draw, packets and probe.";
constexpr std::string_view EntriesHeader =
    "The selection's entries at 1920 x 1080 (front end Task 2): a double click on a character and the Connect\n"
    "button's edges, each ending in its F3 03.";
constexpr std::string_view PreviewHeader =
    "The create preview's viewport (x y width height) for each class on both screens (front end Task 2).";

void ExpectNoDifference(const std::vector<std::string>& differ)
{
    for (const std::string& line : differ)
        ADD_FAILURE() << line;
}

Point Middle(const Rect& rect)
{
    return {rect.x + rect.width / 2, rect.y + rect.height / 2};
}

FrontEndPress PressOf(Gesture gesture, Point at, std::string note)
{
    FrontEndPress press;
    press.gesture = gesture;
    press.areaPixel = at;
    press.note = std::move(note);
    return press;
}

FrontEndPress Click(Point at, std::string note)
{
    return PressOf(Gesture::Left, at, std::move(note));
}

FrontEndPress Hover(Point at, std::string note)
{
    return PressOf(Gesture::Hover, at, std::move(note));
}

FrontEndPress Tap(Key key, std::string note)
{
    FrontEndPress press = PressOf(Gesture::Key, {}, std::move(note));
    press.key = key;
    return press;
}

FrontEndPress Typing(std::string text, std::string note)
{
    FrontEndPress press = PressOf(Gesture::Type, {}, std::move(note));
    press.typed = std::move(text);
    return press;
}

// What a script collects: the frames' lines, in order.
class Script
{
public:
    explicit Script(FrontEndScene& scene) : m_scene(scene) {}

    void Press(const FrontEndPress& press)
    {
        for (std::string& line : m_scene.Play(press))
            m_lines.push_back(std::move(line));
    }
    void ClickOn(const Rect& rect, std::string note)
    {
        Press(Click(Middle(rect), std::move(note)));
    }
    void Add(std::string line)
    {
        m_lines.push_back(std::move(line));
    }
    void Receive(std::string note, std::vector<std::byte> bytes)
    {
        m_lines.push_back(m_scene.Receive(note, std::move(bytes)));
    }
    void Frame(std::string note)
    {
        m_lines.push_back(m_scene.FrameLine(note));
    }
    // A press one area pixel outside each edge of `rect`: it does nothing to the window.
    void Outside(const Rect& rect, std::string_view name)
    {
        const int middleX = rect.x + rect.width / 2;
        const int middleY = rect.y + rect.height / 2;
        Press(Click({rect.x - 1, middleY}, std::format("{} left of it", name)));
        Press(Click({rect.x + rect.width, middleY}, std::format("{} right of it", name)));
        Press(Click({middleX, rect.y - 1}, std::format("{} above it", name)));
        Press(Click({middleX, rect.y + rect.height}, std::format("{} below it", name)));
    }
    // And one at its inside corner: the top left one, or the bottom right.
    void Inside(const Rect& rect, std::string_view name, bool atTheTopLeft)
    {
        const Point inside =
            atTheTopLeft ? Point{rect.x, rect.y} : Point{rect.x + rect.width - 1, rect.y + rect.height - 1};
        Press(Click(inside, std::format("{} inside it", name)));
    }
    void Edges(const Rect& rect, std::string_view name, bool insideAtTheTopLeft)
    {
        Outside(rect, name);
        Inside(rect, name, insideAtTheTopLeft);
    }
    [[nodiscard]] std::vector<std::string> Lines() const
    {
        return m_lines;
    }

private:
    FrontEndScene& m_scene;
    std::vector<std::string> m_lines;
};

std::vector<std::byte> TheServers()
{
    using Entry = Client::Protocol::Session::ServerEntry;
    const std::array<Entry, 4> entries{Entry{400, 10}, Entry{401, 100}, Entry{20, 5}, Entry{0, 0}};
    return Client::Tests::ServerListWithLoads(entries);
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
        Client::FrontEnd::LayoutEscapeWindow(scene.Area(), 6, scene.BufferHeight(Client::Render::TextureSlot{0x72d}));
    script.ClickOn(escape.buttons[2], "the Esc window's options");
    script.Press(Tap(Key::Escape, "Esc closes the panel"));
    script.ClickOn(escape.buttons[3], "the Esc window's close");
    script.ClickOn(bar.credit, "Credit");
    for (int frame = 0; frame < 3; ++frame)
        script.Frame(std::format("credits {}", frame));
    const Client::Render::CanvasTransform center =
        Client::Render::ScreenLayout::For(Wide).Grown(Client::Render::Canvas::Center);
    const Rect close = Client::FrontEnd::LayoutCredits(center.area).close;
    script.Press(Click(Client::Tests::OnTheWindowsCanvas(Wide, Client::Render::Canvas::Center, Middle(close)),
                       "the credits' close"));
    script.Press(Tap(Key::Escape, "Esc opens the Esc window"));
    script.Press(Tap(Key::Escape, "Esc closes it"));
    script.Edges(groups.groupButtons[0], "the first group", true);
    script.Edges(groups.groupButtons[1], "the second group", false);
    script.Edges(bar.credit, "the Credit button", false);
    script.Press(Click(Client::Tests::OnTheWindowsCanvas(Wide, Client::Render::Canvas::Center, Middle(close)),
                       "the credits' close again"));
    script.Edges(bar.menu, "the Menu button", true);
    script.Press(Tap(Key::Escape, "Esc closes the Esc window"));
    return script.Lines();
}

std::vector<Client::Tests::CharacterEntryFields> TwoCharacters()
{
    return {{0, "char0001"}, {3, "char0002", 1}};
}

// Where the two characters of TwoCharacters stand on the windows' canvas at 1920 x 1080: the middle of the points
// where the pick finds each slot (found by scanning the screen, 296 to 424 by 504 to 624 and 792 to 896 by 480 to 584).
constexpr Point FirstCharacter{360, 564};
constexpr Point SecondCharacter{844, 532};

void EnterTheSelection(FrontEndScene& scene, Script& script)
{
    scene.Servers().LogIn();
    scene.Start();
    script.Frame("before the list");
    script.Receive("list", Client::Tests::CharacterListBytes(TwoCharacters(), 2, 0x1f));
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
    {
        script.ClickOn(create.classes[characterClass], std::format("class {}", characterClass));
        script.Edges(create.classes[characterClass], std::format("class {}", characterClass), characterClass % 2 == 0);
    }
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
    script.Edges(bar.create, "the Create button", false);
    script.ClickOn(create.cancel, "Cancel the opened window");
    script.Outside(bar.remove, "the Delete button");
    script.Press(Click(FirstCharacter, "the character again"));
    script.Inside(bar.remove, "the Delete button", false);
    script.Press(Tap(Key::Escape, "Esc closes the notice"));
    script.Edges(bar.menu, "the Menu button", true);
    const Client::FrontEnd::EscapeWindowLayout escape =
        Client::FrontEnd::LayoutEscapeWindow(scene.Area(), 10, scene.BufferHeight(Client::Render::TextureSlot{0x72d}));
    script.ClickOn(escape.buttons[1], "another server");
    script.Frame("the other server");
    return script.Lines();
}

// A fresh list and the character's double click and the Connect button's edges: each ends in the F3 03.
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
    script.Edges(bar.connect, "Connect without a character", true);
    script.Press(Click(SecondCharacter, "the second character"));
    script.Outside(bar.connect, "Connect");
    script.Press(Click(SecondCharacter, "the second character again"));
    script.Inside(bar.connect, "Connect", true);
    script.Frame("after Connect");
    for (std::string& line : script.Lines())
        lines.push_back(std::move(line));
    return lines;
}

std::vector<RecordedCase> DrawnEverywhere()
{
    const Client::Tables::GameData data = Client::Tables::LoadGameData(Client::Tests::RepoDataDir()).Value();
    std::vector<RecordedCase> drawn;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (const Client::Tests::FrontEndState& state : Client::Tests::FrontEndStates())
            drawn.push_back(Client::Tests::DrawnState(state, screen, data));
        for (RecordedCase& layer : Client::Tests::DrawnSceneLayers(screen))
            drawn.push_back(std::move(layer));
    }
    return drawn;
}
} // namespace

TEST(FrontEndScenesTest, TheLoginPressesReplay)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(FrontEndData("login-presses.txt"), TheLoginPresses(), LoginHeader));
}

TEST(FrontEndScenesTest, TheSelectionPressesReplay)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(FrontEndData("selection-presses.txt"), TheSelectionPresses(), SelectionHeader));
}

TEST(FrontEndScenesTest, TheSelectionEntriesReplay)
{
    ExpectNoDifference(
        Client::Tests::CompareOrRecord(FrontEndData("selection-entries.txt"), TheSelectionEntries(), EntriesHeader));
}

TEST(FrontEndScenesTest, ThePressesKeepTheCredentialsOutOfTheLines)
{
    for (const std::string& line : TheLoginPresses())
    {
        EXPECT_EQ(line.find("user0001"), std::string::npos) << line;
        EXPECT_EQ(line.find("pass0002"), std::string::npos) << line;
    }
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

TEST(FrontEndScenesTest, TheRecordedQuadsAreTodays)
{
    const std::vector<RecordedCase> drawn = DrawnEverywhere();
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
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
}
