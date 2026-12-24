#pragma once

#include "Core/PixelSize.h"
#include "Kernel/WorldState.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Tables/GameData.h"
#include "Input/Key.h"
#include "Events/EventMapObject.h"
#include "Kernel/OwnInventory.h"
#include "Maps/MapId.h"
#include "Render/CanvasTransform.h"
#include "Tables/DialogTable.h"
#include "support/GuiScenes.h"
#include "support/TemporaryFolder.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The presses on the game's dialogs, the panels' dialog and the /move window (dialogs family, Task 2): each case opens
// one dialog in a real game scene (by a packet where the game has one, otherwise by the game's own openers, as Task 1's
// states do), presses it once (a click, Enter, Esc, a held arrow, a typed text) and asserts the change the press is
// named for. A click at a button's edge, one pixel inside and one outside, is two cases: the inside one changes
// something, the outside one changes nothing (lesson 14). The cases are recorded (data/dialogs/presses-*.txt) with the
// pre-split source and replayed after each family task against the same files.
namespace Client::Tests
{
// An inclusive range of reference units: a box whose right edge is exclusive in the step ends one unit before it.
struct Span
{
    int low = 0;
    int high = 0;
};

// A box of the Hud canvas in reference units, edges included.
struct Box
{
    Span x;
    Span y;
    // The canvas whose reference units the box is in (the /move window reads the mouse on the Left canvas).
    Render::Canvas canvas = Render::Canvas::Hud;
};

// [left, left + width) × [top, top + height): what the steps with `<` write.
[[nodiscard]] Box BoxOfSize(int left, int top, int width, int height);
// [left, right] × [top, bottom]: what the steps and draws with `<=` write.
[[nodiscard]] Box BoxOfEdges(int left, int top, int right, int bottom);

// The mouse, in whole screen pixels of the Hud canvas, that the game's own conversion (floor of the canvas's reference
// units) reads as `reference`: the first pixel of that unit.
struct MousePixel
{
    int x = 0;
    int y = 0;
};

// Where one side of a box is pressed: the pixel one inside the edge and the one just outside it, at the middle of the
// other axis.
struct EdgePress
{
    std::string note;
    MousePixel pixel;
    bool inside = false;
};

// The pixel at the middle of a box on a screen.
[[nodiscard]] MousePixel MiddlePixelOf(const Box& box, Core::PixelSize screen);

// The eight presses of a box's edges at a screen size: left, right, top and bottom, each inside and outside.
[[nodiscard]] std::vector<EdgePress> EdgePressesOf(const Box& box, Core::PixelSize screen);

// What a press changes, asserted on the frames it plays (its move, its button frames and the idle step after).
struct Reach
{
    // 0x7d3a10c and 0x7d3a110 at the end of the case.
    std::optional<std::int32_t> open{};
    std::optional<std::int32_t> waiting{};
    // Nothing changed: both dialogs as they were opened, no packet, no sound, and the world's state as the press's
    // first frame left it, the mouse moved and nothing pressed yet (StateOfTheWorld: the dialogs, the fields, the jewel
    // mix, the list, the panels' dialog and the options panel; not the look of the buttons, which a hover changes).
    bool nothing = false;
    // Both dialogs as the opener left them (`open` and `waiting` without naming them).
    bool stays = false;
    // Each of these (hex) is in the packets the GameServer got during the case, and `noPacket` says there is none.
    std::vector<std::string> sent{};
    bool noPacket = false;
    // The dialogs' button sound (0x19) was requested (true) or not (false) during the press.
    std::optional<bool> sound{};
    // A substring of the last frame's line (a window's state, a field).
    std::string line{};
    // A substring of the press's first frame (the one where the mouse moved or the key went down): what the first step
    // leaves, before the idle step that follows (a timer one step from its end).
    std::string firstFrame{};
    // The first frame (the mouse moved) draws something different from the same case's outside press (a lit button).
    bool lights = false;
};

// The press of one case: a point of the Hud canvas (or a key, a text) and how it is made.
struct PressOf
{
    Gesture gesture = Gesture::Left;
    MousePixel pixel;
    Input::Key key{};
    std::string text{};
    std::int32_t frames = 0;
    // Wheel: the notches turned.
    float notches = 0.0f;
    // The click is followed by the platform's double click (the second down of the pair), then the button up.
    bool doubleClick = false;
};

class DialogPressScene;

// How a case opens its dialog in the scene (the world is reset before).
using Opener = std::function<void(DialogPressScene& scene)>;

// The box a case presses, read from the world the opener made (a dialog's buttons are where its opener put them).
using BoxOfTheScene = std::function<Box(DialogPressScene& scene)>;

struct PressCase
{
    std::string name;
    Opener open{};
    PressOf press{};
    Reach reach{};
    // Cases with the same pair id (an edge's inside and outside) are compared for `lights`.
    std::string pair{};
    // The case leaves the game scene unusable for the next one (a logout order, the game closing, a panel left open):
    // the scene is built again after it.
    bool spoilsTheScene = false;
    // With an `aim`, the press is the pixel of its box that `side` names (left-in, left-out, right-in, right-out,
    // top-in, top-out, bottom-in, bottom-out, or middle) at the size of the scene, found after the opener ran.
    BoxOfTheScene aim{};
    std::string side{};
};

// A game scene in Lorencia on a screen, fixed for presses on the dialogs.
class DialogPressScene final : public GuiScene
{
public:
    // `skin`: the scene's skin, season1's by default.
    explicit DialogPressScene(Core::PixelSize screen, std::string skin = {}) : GuiScene(screen), m_skin(std::move(skin))
    {
    }

    // The scene is built inside a test body, not run by the framework.
    void TestBody() override {}

    // The fixture's SetUp and TearDown, for a scene built inside a test body (a test plays two sizes).
    void Begin()
    {
        SetUp();
    }
    void End()
    {
        TearDown();
    }

    // The case, played from a clean dialog state. Its lines: a "case" line, the press's frames and the idle step after.
    [[nodiscard]] std::vector<std::string> PlayTheCase(const PressCase& pressCase);

    // `name` of Task 1's states opened in this scene's world (the state's own mouse and inputs are not used).
    void OpenTheState(std::string_view name);
    // The scene's clock in milliseconds (the panels' dialog counts its timer in it).
    [[nodiscard]] std::uint32_t NowMs();
    // The friend chat rooms' sockets are watched in this case: its lines end with what they were given.
    void WatchTheChatRooms();
    // A packet from the GameServer, taken by the session at the end of the next frame.
    void Packet(std::vector<std::byte> plain);
    // One frame whose line the case keeps.
    std::string Frame(std::string_view label);
    // The screen x of the first vertex of each of the GUI's draws in the last frame.
    [[nodiscard]] std::vector<float> GuiStartsOfTheLastFrame() const;

    // The world as a case starts: no dialog, no click waiting, the fields empty.
    void ResetTheWorld();

    [[nodiscard]] Kernel::WorldState& World()
    {
        return *m_world;
    }
    [[nodiscard]] const Tables::GameData& Data() const
    {
        return *m_data;
    }
    [[nodiscard]] Render::Text::ITextMeasure& Measure()
    {
        return m_letters;
    }
    // The Dialog.bmd the dialogs' steps read (0x8d's answers lead to its records), replaced by one made for the case.
    void UseTheDialogTable(Tables::DialogTable table);

    // A press at a pixel of the Hud canvas, played as the script plays it.
    [[nodiscard]] std::vector<std::string> PlayThePress(const PressOf& press, std::string_view note);

    // The frames the case played, for the helpers.
    [[nodiscard]] const std::vector<std::string>& CaseLines() const
    {
        return m_caseLines;
    }
    // What each of the case's frames drew, one word per line of CaseLines (the same order): never written to the
    // recordings, only compared between two frames of the same run (the lit check).
    [[nodiscard]] const std::vector<std::uint32_t>& LooksOfTheCase() const
    {
        return m_looks;
    }

protected:
    std::string SkinName() const override
    {
        return m_skin.empty() ? GuiScene::SkinName() : m_skin;
    }
    // SceneTest's and GuiScene's SetUp, with a character chosen in the session between the login and the entry (the
    // Esc menu's exits read it, as they do in a game that came through the character list).
    void SetUp() override;
    void TheWorld() override;

private:
    // The frame's probe, which also keeps the frame's look (LooksOfTheCase) beside its line.
    [[nodiscard]] std::string ProbeOfTheFrame();
    [[nodiscard]] std::uint32_t LookOfTheFrame() const;
    // What a press can change in the world, as text: the probe's fields without the buttons' look, the draw's leftovers
    // and the counters of a step.
    [[nodiscard]] std::string StateOfTheWorld(bool optionsOpen) const;
    void CheckTheReach(const PressCase& pressCase, const std::vector<std::string>& lines, std::int32_t openedWith,
                       std::int32_t waitedWith, const std::string& stateBefore);

    std::string m_skin;
    std::vector<std::string> m_caseLines;
    std::vector<std::uint32_t> m_looks;
    // StateOfTheWorld after each of those frames.
    std::vector<std::string> m_states;
    bool m_roomsEnabled = false;
    bool m_roomsWatched = false;
    // The Dialog.bmd the scene loaded, kept while a case uses its own.
    Tables::DialogTable m_realDialogs;
    // The data root the scene reads and writes: the repository's Data, linked, with its own copy of Macro.txt.
    std::optional<TemporaryFolder> m_dataCopy;
    // The scene's map and event object as it entered (an event box's state sets both).
    Maps::MapId m_map{};
    std::optional<Events::EventMapObject> m_eventObject;
    // The inventory the scene entered with, which each case starts from (the jewel mix counts what is in it).
    std::optional<Kernel::OwnInventory> m_inventory;
};

// The packets a frame line holds (hex, in order); empty if none.
[[nodiscard]] std::vector<std::string> PacketsOfTheLine(std::string_view line);

// The scripts of each group at a screen size, in the order they are recorded.
enum class PressGroup : std::uint8_t
{
    MenuAndNotices,
    Boxes,
    Questions,
    Mix,
    PanelsAndMove,
};

inline constexpr std::size_t PressGroupCount = 5;

[[nodiscard]] std::string_view PressGroupFile(PressGroup group);
[[nodiscard]] std::string_view PressGroupHeader(PressGroup group);
[[nodiscard]] std::vector<PressCase> PressCasesOf(PressGroup group, Core::PixelSize screen);

// The sizes the groups are recorded at, in the order of their files.
inline constexpr std::array<Core::PixelSize, 2> PressScreens{Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}};

// Every case of the group at each of `screens`, each with a "screen" line before its cases; with PressScreens, the
// lines to compare with or record into the group's file.
[[nodiscard]] std::vector<std::string> PlayTheGroup(PressGroup group, std::span<const Core::PixelSize> screens);
} // namespace Client::Tests
