#include "support/FrontEndScripts.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/CreditsWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/ServerListWindow.h"
#include "Input/Key.h"
#include "Protocol/Session/BuildConstants.h"
#include "Protocol/Session/ServerList.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Widget.h"
#include "support/CharacterPackets.h"
#include "support/FrontEndScenes.h"
#include "support/GuiScenes.h"
#include "support/SessionPackets.h"

#include <array>
#include <cstddef>
#include <functional>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr int LoginEscapeLines = 6;
constexpr int SelectionEscapeLines = 10;
// The servers a group of the list holds and the group the scripts choose.
constexpr std::size_t ChosenGroupServers = 2;
constexpr std::size_t ClassCount = 5;

Ui::Rect NoticeOk(const FrontEndScene& scene)
{
    return scene.Screen() == FrontEndScreen::Login ? *scene.Login().WindowsNow().notice.Layout().ok
                                                   : *scene.Selection().WindowsNow().notice.Layout().ok;
}

FrontEnd::EscapeWindowLayout EscapeLayoutOf(const FrontEndScene& scene, int lines)
{
    return FrontEnd::LayoutEscapeWindow(scene.Area(), lines, scene.BufferHeight(EscapeLineSlot));
}

void ClickRect(FrontEndScene& scene, const Ui::Rect& rect, std::string note)
{
    static_cast<void>(scene.Play(Click(Middle(rect), std::move(note))));
}
} // namespace

Ui::Point Middle(const Ui::Rect& rect)
{
    return {rect.x + rect.width / 2, rect.y + rect.height / 2};
}

FrontEndPress PressOf(Gesture gesture, Ui::Point at, std::string note)
{
    FrontEndPress press;
    press.gesture = gesture;
    press.areaPixel = at;
    press.note = std::move(note);
    return press;
}

FrontEndPress Click(Ui::Point at, std::string note)
{
    return PressOf(Gesture::Left, at, std::move(note));
}

FrontEndPress Hover(Ui::Point at, std::string note)
{
    return PressOf(Gesture::Hover, at, std::move(note));
}

FrontEndPress Tap(Input::Key key, std::string note)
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

void Script::Press(const FrontEndPress& press)
{
    for (std::string& line : m_scene.Play(press))
        m_lines.push_back(std::move(line));
}

void Script::ClickOn(const Ui::Rect& rect, std::string note)
{
    Press(Click(Middle(rect), std::move(note)));
}

void Script::Add(std::string line)
{
    m_lines.push_back(std::move(line));
}

void Script::Receive(std::string note, std::vector<std::byte> bytes)
{
    m_lines.push_back(m_scene.Receive(note, std::move(bytes)));
}

void Script::Frame(std::string note)
{
    m_lines.push_back(m_scene.FrameLine(note));
}

std::vector<std::byte> TheServers()
{
    using Entry = Protocol::Session::ServerEntry;
    const std::array<Entry, 4> entries{Entry{400, 10}, Entry{401, 100}, Entry{20, 5}, Entry{0, 0}};
    return ServerListWithLoads(entries);
}

std::vector<CharacterEntryFields> TwoCharacters()
{
    return {{0, "char0001"}, {3, "char0002", 1}};
}

void AtTheFirstFrame(FrontEndScene& scene)
{
    scene.Start();
    scene.Run("entered");
}

void AtTheList(FrontEndScene& scene)
{
    AtTheFirstFrame(scene);
    static_cast<void>(scene.Receive("hello", Hello()));
    static_cast<void>(scene.Receive("list", TheServers()));
}

void AtTheGroup(FrontEndScene& scene)
{
    AtTheList(scene);
    ClickRect(scene, scene.ListLayout(ChosenGroupServers).groupButtons[0], "group");
}

void AtTheFullServerNotice(FrontEndScene& scene)
{
    AtTheGroup(scene);
    ClickRect(scene, scene.ListLayout(ChosenGroupServers).serverButtons[1], "the full server");
}

void AtTheAccountWindow(FrontEndScene& scene)
{
    AtTheGroup(scene);
    ClickRect(scene, scene.ListLayout(ChosenGroupServers).serverButtons[0], "the server");
    static_cast<void>(scene.Receive("address", AddressReply("10.0.0.2", 55901)));
    scene.Run("connecting");
    static_cast<void>(scene.Receive("game hello", GameHello(1, Protocol::Session::ClientVersion)));
}

void AtTheTypedAccount(FrontEndScene& scene)
{
    AtTheAccountWindow(scene);
    const FrontEnd::LoginLayout login = FrontEnd::LayoutLogin(scene.Area());
    static_cast<void>(scene.Play(Typing("user0001", "the account's text")));
    static_cast<void>(scene.Play(Tap(Input::Key::Tab, "Tab to the password")));
    ClickRect(scene, login.password, "the password");
    static_cast<void>(scene.Play(Typing("pass0002", "the password's text")));
}

void AtTheRejection(FrontEndScene& scene)
{
    AtTheTypedAccount(scene);
    static_cast<void>(scene.Play(Tap(Input::Key::Enter, "Enter sends the login")));
    static_cast<void>(scene.Receive("rejected", LoginResult(0)));
}

void AtTheLoginEscapeWindow(FrontEndScene& scene)
{
    AtTheList(scene);
    ClickRect(scene, Ui::LayoutMenuBar(scene.Area()).menu, "Menu");
}

void AtTheCredits(FrontEndScene& scene)
{
    AtTheList(scene);
    ClickRect(scene, Ui::LayoutMenuBar(scene.Area()).credit, "Credit");
    for (int frame = 0; frame < 3; ++frame)
        scene.Run("credits");
}

void AtTheSelection(FrontEndScene& scene)
{
    scene.Servers().LogIn();
    scene.Start();
    scene.Run("before the list");
    static_cast<void>(scene.Receive("list", CharacterListBytes(TwoCharacters(), 2, 0x1f)));
    scene.Run("settling");
}

void AtTheNoticeBeforeTheList(FrontEndScene& scene)
{
    scene.Servers().LogIn();
    scene.Start();
    scene.Run("before the list");
    scene.Servers().socket.peerClosed = true;
    scene.Run("the session fails");
    scene.Run("the notice");
}

void AtAChosenCharacter(FrontEndScene& scene)
{
    AtTheSelection(scene);
    static_cast<void>(scene.Play(Click(FirstCharacter, "the first character")));
}

void AtTheCreateWindow(FrontEndScene& scene)
{
    AtTheSelection(scene);
    ClickRect(scene, FrontEnd::LayoutSelectionBar(scene.Area()).create, "Create");
}

void AtTheNamedCreateWindow(FrontEndScene& scene)
{
    AtTheCreateWindow(scene);
    static_cast<void>(scene.Play(Typing("newchar1", "the new name")));
}

void AtTheDeletionNotice(FrontEndScene& scene)
{
    AtAChosenCharacter(scene);
    ClickRect(scene, FrontEnd::LayoutSelectionBar(scene.Area()).remove, "Delete");
}

void AtTheSelectionEscapeWindow(FrontEndScene& scene)
{
    AtTheSelection(scene);
    ClickRect(scene, FrontEnd::LayoutSelectionBar(scene.Area()).menu, "Menu");
}

std::vector<EdgePress> EdgePressesOf(const EdgeControl& control)
{
    std::vector<EdgePress> presses;
    struct Where
    {
        std::string_view name;
        bool inside;
        Ui::Point (*at)(const Ui::Rect&);
    };
    static const std::array<Where, 8> Wheres{{
        {"one pixel left of it", false, [](const Ui::Rect& r) { return Ui::Point{r.x - 1, r.y + r.height / 2}; }},
        {"one pixel right of it", false,
         [](const Ui::Rect& r) { return Ui::Point{r.x + r.width, r.y + r.height / 2}; }},
        {"one pixel above it", false, [](const Ui::Rect& r) { return Ui::Point{r.x + r.width / 2, r.y - 1}; }},
        {"one pixel below it", false, [](const Ui::Rect& r) { return Ui::Point{r.x + r.width / 2, r.y + r.height}; }},
        {"its left edge", true, [](const Ui::Rect& r) { return Ui::Point{r.x, r.y + r.height / 2}; }},
        {"its right edge", true, [](const Ui::Rect& r) { return Ui::Point{r.x + r.width - 1, r.y + r.height / 2}; }},
        {"its top edge", true, [](const Ui::Rect& r) { return Ui::Point{r.x + r.width / 2, r.y}; }},
        {"its bottom edge", true, [](const Ui::Rect& r) { return Ui::Point{r.x + r.width / 2, r.y + r.height - 1}; }},
    }};
    for (const Where& where : Wheres)
    {
        FrontEndScene scene(control.screen, Wide);
        control.reach(scene);
        FrontEndPress press = Click(where.at(control.rect(scene)), std::format("{} {}", control.name, where.name));
        press.canvas = control.canvas;
        presses.push_back({std::string(where.name), where.inside, scene.Play(press).back()});
    }
    return presses;
}

namespace
{
EdgeControl LoginControl(std::string name, std::function<void(FrontEndScene&)> reach,
                         std::function<Ui::Rect(FrontEndScene&)> rect)
{
    return {std::move(name), FrontEndScreen::Login, Render::Canvas::Scene, std::move(reach), std::move(rect)};
}

EdgeControl SelectionControl(std::string name, std::function<void(FrontEndScene&)> reach,
                             std::function<Ui::Rect(FrontEndScene&)> rect)
{
    return {std::move(name), FrontEndScreen::Selection, Render::Canvas::Scene, std::move(reach), std::move(rect)};
}
} // namespace

std::vector<EdgeControl> LoginEdgeControls()
{
    std::vector<EdgeControl> controls;
    for (std::size_t group = 0; group < 3; ++group)
    {
        controls.push_back(LoginControl(std::format("group {}", group), AtTheList, [group](FrontEndScene& scene)
                                        { return scene.ListLayout(ChosenGroupServers).groupButtons[group]; }));
    }
    for (std::size_t server = 0; server < ChosenGroupServers; ++server)
    {
        controls.push_back(LoginControl(std::format("server {}", server), AtTheGroup, [server](FrontEndScene& scene)
                                        { return scene.ListLayout(ChosenGroupServers).serverButtons[server]; }));
    }
    controls.push_back(LoginControl("the full server's notice OK", AtTheFullServerNotice,
                                    [](FrontEndScene& scene) { return NoticeOk(scene); }));
    controls.push_back(LoginControl("the account field", AtTheTypedAccount,
                                    [](FrontEndScene& scene) { return FrontEnd::LayoutLogin(scene.Area()).account; }));
    controls.push_back(LoginControl("the password field", AtTheAccountWindow,
                                    [](FrontEndScene& scene) { return FrontEnd::LayoutLogin(scene.Area()).password; }));
    controls.push_back(LoginControl("the login's OK", AtTheTypedAccount,
                                    [](FrontEndScene& scene) { return FrontEnd::LayoutLogin(scene.Area()).ok; }));
    controls.push_back(LoginControl("the login's Cancel", AtTheAccountWindow,
                                    [](FrontEndScene& scene) { return FrontEnd::LayoutLogin(scene.Area()).cancel; }));
    controls.push_back(LoginControl("the rejection's notice OK", AtTheRejection,
                                    [](FrontEndScene& scene) { return NoticeOk(scene); }));
    controls.push_back(
        LoginControl("Menu", AtTheList, [](FrontEndScene& scene) { return Ui::LayoutMenuBar(scene.Area()).menu; }));
    controls.push_back(
        LoginControl("Credit", AtTheList, [](FrontEndScene& scene) { return Ui::LayoutMenuBar(scene.Area()).credit; }));
    // The Esc window's second button (another server) is disabled at the login (EscapeWindow::Arm): a press on it does
    // nothing inside or out, so it has no edges to tell.
    for (const std::size_t button : {std::size_t{0}, std::size_t{2}, std::size_t{3}})
    {
        controls.push_back(LoginControl(std::format("the Esc window's button {}", button), AtTheLoginEscapeWindow,
                                        [button](FrontEndScene& scene)
                                        { return EscapeLayoutOf(scene, LoginEscapeLines).buttons[button]; }));
    }
    EdgeControl close = LoginControl("the credits' close", AtTheCredits,
                                     [](FrontEndScene& scene)
                                     {
                                         const Render::CanvasTransform center =
                                             Render::ScreenLayout::For(scene.Size()).Grown(Render::Canvas::Center);
                                         return FrontEnd::LayoutCredits(center.area).close;
                                     });
    close.canvas = Render::Canvas::Center;
    controls.push_back(std::move(close));
    return controls;
}

std::vector<EdgeControl> SelectionEdgeControls()
{
    std::vector<EdgeControl> controls;
    controls.push_back(SelectionControl("Create", AtTheSelection, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutSelectionBar(scene.Area()).create; }));
    controls.push_back(SelectionControl("Menu", AtTheSelection, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutSelectionBar(scene.Area()).menu; }));
    controls.push_back(SelectionControl("Connect", AtAChosenCharacter, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutSelectionBar(scene.Area()).connect; }));
    controls.push_back(SelectionControl("Delete", AtAChosenCharacter, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutSelectionBar(scene.Area()).remove; }));
    for (std::size_t characterClass = 0; characterClass < ClassCount; ++characterClass)
    {
        // The window opens with class 1 chosen: a press on that one changes nothing, so its edges start from class 0.
        const auto reach = [characterClass](FrontEndScene& scene)
        {
            AtTheSelection(scene);
            ClickRect(scene, FrontEnd::LayoutSelectionBar(scene.Area()).create, "Create");
            if (characterClass == 1)
                ClickRect(scene, FrontEnd::LayoutCreateWindow(scene.Area(), 0).classes[0], "class 0");
        };
        controls.push_back(
            SelectionControl(std::format("class {}", characterClass), reach, [characterClass](FrontEndScene& scene)
                             { return FrontEnd::LayoutCreateWindow(scene.Area(), 0).classes[characterClass]; }));
    }
    controls.push_back(SelectionControl("the create window's OK", AtTheNamedCreateWindow, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutCreateWindow(scene.Area(), 0).ok; }));
    controls.push_back(SelectionControl("the create window's Cancel", AtTheCreateWindow, [](FrontEndScene& scene)
                                        { return FrontEnd::LayoutCreateWindow(scene.Area(), 0).cancel; }));
    controls.push_back(SelectionControl("the deletion's notice OK", AtTheDeletionNotice,
                                        [](FrontEndScene& scene) { return NoticeOk(scene); }));
    for (std::size_t button = 0; button < 4; ++button)
    {
        controls.push_back(SelectionControl(std::format("the Esc window's button {}", button),
                                            AtTheSelectionEscapeWindow, [button](FrontEndScene& scene)
                                            { return EscapeLayoutOf(scene, SelectionEscapeLines).buttons[button]; }));
    }
    return controls;
}

std::vector<std::string> EdgeLinesOf(const std::vector<EdgeControl>& controls)
{
    std::vector<std::string> lines;
    for (const EdgeControl& control : controls)
    {
        for (const EdgePress& press : EdgePressesOf(control))
            lines.push_back(std::format("edge {} {}: {}", control.name, press.where, press.line));
    }
    return lines;
}

std::string WithoutTheLabel(const std::string& line)
{
    const std::size_t step = line.find(" step ");
    return step == std::string::npos ? line : line.substr(step);
}
} // namespace Client::Tests
