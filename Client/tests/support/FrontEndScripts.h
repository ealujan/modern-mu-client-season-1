#pragma once

#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Render/CanvasTransform.h"
#include "Ui/Widget.h"
#include "support/CharacterPackets.h"
#include "support/FrontEndScenes.h"
#include "support/GuiScenes.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

// The front end's scripts, shared by the scenes' layers and the presses' tests (front end Task 2): the presses, the
// states a fresh scene is taken to, and the edge presses around each control.
namespace Client::Tests
{
inline constexpr Core::PixelSize Wide{1920, 1080};

[[nodiscard]] Ui::Point Middle(const Ui::Rect& rect);
[[nodiscard]] FrontEndPress PressOf(Gesture gesture, Ui::Point at, std::string note);
[[nodiscard]] FrontEndPress Click(Ui::Point at, std::string note);
[[nodiscard]] FrontEndPress Hover(Ui::Point at, std::string note);
[[nodiscard]] FrontEndPress Tap(Input::Key key, std::string note);
[[nodiscard]] FrontEndPress Typing(std::string text, std::string note);

// What a script collects: the frames' lines, in order.
class Script
{
public:
    explicit Script(FrontEndScene& scene) : m_scene(scene) {}

    void Press(const FrontEndPress& press);
    void ClickOn(const Ui::Rect& rect, std::string note);
    void Add(std::string line);
    void Receive(std::string note, std::vector<std::byte> bytes);
    void Frame(std::string note);
    [[nodiscard]] std::vector<std::string> Lines() const
    {
        return m_lines;
    }

private:
    FrontEndScene& m_scene;
    std::vector<std::string> m_lines;
};

// The list the ConnectServer sends: two servers of one group, one of another, one of a third.
[[nodiscard]] std::vector<std::byte> TheServers();
[[nodiscard]] std::vector<CharacterEntryFields> TwoCharacters();

// Where the two characters of TwoCharacters stand on the windows' canvas at 1920 x 1080: the middle of the points
// where the pick finds each slot (found by scanning the screen, 296 to 424 by 504 to 624 and 792 to 896 by 480 to 584).
inline constexpr Ui::Point FirstCharacter{360, 564};
inline constexpr Ui::Point SecondCharacter{844, 532};

// A fresh scene taken to a state, its frames' lines thrown away. Each starts the scene, so `WithoutTheCursor()` and the
// data's changes go before. The login's:
void AtTheFirstFrame(FrontEndScene& scene);
void AtTheList(FrontEndScene& scene);
void AtTheGroup(FrontEndScene& scene);
void AtTheFullServerNotice(FrontEndScene& scene);
void AtTheAccountWindow(FrontEndScene& scene);
// The password focused, both typed.
void AtTheTypedAccount(FrontEndScene& scene);
void AtTheRejection(FrontEndScene& scene);
void AtTheLoginEscapeWindow(FrontEndScene& scene);
void AtTheCredits(FrontEndScene& scene);
// The selection's: the list, a character chosen, the create window (it opens with class 1 chosen; a name typed), the
// deletion's confirmation and the Esc window.
void AtTheSelection(FrontEndScene& scene);
// Before the list: the session fails, and the scene shows its notice without the list (it draws nothing else).
void AtTheNoticeBeforeTheList(FrontEndScene& scene);
void AtAChosenCharacter(FrontEndScene& scene);
void AtTheCreateWindow(FrontEndScene& scene);
void AtTheNamedCreateWindow(FrontEndScene& scene);
void AtTheDeletionNotice(FrontEndScene& scene);
void AtTheSelectionEscapeWindow(FrontEndScene& scene);

// A control of the front end whose edges are pressed: each press runs in a fresh scene taken to `reach`'s state, with
// the control enabled, visible and not covered, so that a press inside can tell from one outside.
struct EdgeControl
{
    std::string name;
    FrontEndScreen screen = FrontEndScreen::Login;
    // The canvas whose area pixels `rect` is in.
    Render::Canvas canvas = Render::Canvas::Scene;
    std::function<void(FrontEndScene&)> reach;
    // The control's rectangle, read from the scene `reach` left.
    std::function<Ui::Rect(FrontEndScene&)> rect;
};

// One press at an edge: where, whether it is inside the rectangle, and its last frame's line (the release's).
struct EdgePress
{
    std::string where;
    bool inside = false;
    std::string line;
};

// The eight presses around the control: one area pixel outside each side and one on each inside edge, each at the
// side's middle.
[[nodiscard]] std::vector<EdgePress> EdgePressesOf(const EdgeControl& control);

[[nodiscard]] std::vector<EdgeControl> LoginEdgeControls();
[[nodiscard]] std::vector<EdgeControl> SelectionEdgeControls();

// The recording of the controls' edge presses: "<control> <where>: <line>".
[[nodiscard]] std::vector<std::string> EdgeLinesOf(const std::vector<EdgeControl>& controls);

// A frame's line without its label: what the press did, to tell two presses' effects.
[[nodiscard]] std::string WithoutTheLabel(const std::string& line);
} // namespace Client::Tests
