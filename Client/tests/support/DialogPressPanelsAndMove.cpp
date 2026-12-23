#include "Render/CanvasTransform.h"
#include "Ui/OldWindowBase.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Ui/ChatInput.h"
#include "Ui/PanelDialog.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <initializer_list>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The panels' dialog (the question the guild and castle panels open, answered by its buttons, Enter, Esc, its timer and
// its field) and the /move window (M opens it; its rows, close row and outside).
namespace Client::Tests
{
namespace
{
using Input::Key;

Ui::PanelDialogState& DialogOf(DialogPressScene& scene)
{
    return scene.World().Panels().delegated.panelDialog;
}

// The panels' dialog as its opener leaves it, with the chat rooms' sockets watched.
Opener OpenThePanelDialog(std::string state)
{
    return [state = std::move(state)](DialogPressScene& scene)
    {
        scene.WatchTheChatRooms();
        scene.OpenTheState(state);
    };
}

// The field's dialog as the castle's windows open it: the shared EDIT's close, which the answer needs (Task 1's state
// has none, and no panel of the guild opens a field).
Opener OpenTheFieldDialog(std::string state)
{
    return [state = std::move(state)](DialogPressScene& scene)
    {
        scene.WatchTheChatRooms();
        scene.OpenTheState(state);
        Kernel::WorldState& world = scene.World();
        DialogOf(scene).closeField = [&world]()
        {
            Ui::ChatInputState& input = world.ChatInput();
            input.dialogEdit.text.Clear();
            Ui::ShowTheDialogField(input, Ui::HiddenWindow);
            input.messageLength = 0;
        };
    };
}

// The timer's end set from the scene's own clock, `elapsed` ms after it was opened (the state's opening time is the
// states' own).
Opener OpenTheTimedDialog(const std::string& state, std::uint32_t elapsed)
{
    return [state, elapsed](DialogPressScene& scene)
    {
        scene.WatchTheChatRooms();
        scene.OpenTheState(state);
        Ui::PanelDialogState& dialog = DialogOf(scene);
        dialog.timerEnd = scene.NowMs() + dialog.timerMs - elapsed;
    };
}

// A button's box, [x, x + width) × [y, y + height) as ClickTheButton reads it, where the opener placed it.
BoxOfTheScene ButtonBox(std::size_t button)
{
    return [button](DialogPressScene& scene)
    {
        const Ui::OldWindowBase& base = DialogOf(scene).buttons[button].base;
        return BoxOfSize(base.x, base.y, base.width, base.height);
    };
}

// The dialog's owner is the guild relationship: only Confirm (accepted) and Cancel (refused) answer it with a packet.
const Reach Answered{.open = 0, .noPacket = true, .line = "panel=0x0/"};
const Reach Confirmed{.open = 0, .sent = {"c108e60000010000"}, .line = "panel=0x0/"};
const Reach Refused{.open = 0, .sent = {"c108e60000000000"}, .line = "panel=0x0/"};

void AddTheButtons(std::vector<PressCase>& cases, const std::string& state, std::initializer_list<std::size_t> buttons)
{
    const Opener open = OpenThePanelDialog(state);
    for (const std::size_t button : buttons)
    {
        const Reach& answered = button == Ui::PanelConfirmButton  ? Confirmed
                                : button == Ui::PanelCancelButton ? Refused
                                                                  : Answered;
        Append(cases,
               LateEdgeCases(std::format("{} button-{}", state, button), open, ButtonBox(button), answered, true));
    }
}

void AddTheButtonSets(std::vector<PressCase>& cases)
{
    AddTheButtons(cases, "panels-ok", {Ui::PanelOkButton});
    AddTheButtons(cases, "panels-yes-no", {Ui::PanelOkButton, Ui::PanelNoButton});
    AddTheButtons(cases, "panels-confirm-cancel", {Ui::PanelConfirmButton, Ui::PanelCancelButton});
    // Other sizes of the box move its buttons.
    AddTheButtons(cases, "panels-ten-lines", {Ui::PanelOkButton, Ui::PanelNoButton});
    AddTheButtons(cases, "panels-one-line", {Ui::PanelOkButton});
    AddTheButtons(cases, "panels-placed-at-the-top", {Ui::PanelOkButton, Ui::PanelNoButton});
}

// Enter answers only with a text field; Esc answers by the flags (OK, yes/no, confirm).
void AddTheKeys(std::vector<PressCase>& cases)
{
    for (const char* state : {"panels-ok", "panels-yes-no", "panels-confirm-cancel"})
    {
        const Opener open = OpenThePanelDialog(state);
        cases.push_back(CaseOf(std::format("{} enter", state), open, KeyPress(Key::Enter),
                               Reach{.noPacket = true, .line = "panel=0x3e8/"}));
        cases.push_back(CaseOf(std::format("{} escape", state), open, KeyPress(Key::Escape), Answered));
    }
}

// The dialog runs out when its end is reached and the step answers with the timeout; one millisecond short of it, the
// step of the next frame does.
void AddTheTimers(std::vector<PressCase>& cases)
{
    const Reach stays{.noPacket = true, .line = "panel=0x3e8/"};
    const Reach aStepLater{.open = 0, .noPacket = true, .line = "panel=0x0/", .firstFrame = "panel=0x3e8/"};
    const Reach atOnce{.open = 0, .noPacket = true, .line = "panel=0x0/", .firstFrame = "panel=0x0/"};
    const auto add = [&cases](const std::string& name, const char* state, std::uint32_t elapsed, const Reach& reach)
    { cases.push_back(CaseOf(name, OpenTheTimedDialog(state, elapsed), HoverAt({4, 4}), reach)); };
    add("panels-timer-0ms stays-open", "panels-timer-0ms", 0, stays);
    add("panels-timer-2500ms stays-open", "panels-timer-2500ms", 2500, stays);
    add("panels-timer-4999ms runs-out-a-step-later", "panels-timer-2500ms", 4999, aStepLater);
    add("panels-timer-5000ms runs-out", "panels-timer-5000ms", 5000, atOnce);
}

// The field: Enter answers with what was typed (the OK), the OK button too, Esc answers.
void AddTheFields(std::vector<PressCase>& cases)
{
    for (const char* state : {"panels-field-empty", "panels-field-typed"})
    {
        const Opener open = OpenTheFieldDialog(state);
        cases.push_back(CaseOf(std::format("{} enter", state), open, KeyPress(Key::Enter), Answered));
        cases.push_back(CaseOf(std::format("{} escape", state), open, KeyPress(Key::Escape), Answered));
        Append(cases, LateEdgeCases(std::format("{} ok", state), open, ButtonBox(Ui::PanelOkButton), Answered, true));
    }
    // Typed through the platform's text event (the EDIT takes it), then Enter.
    const Opener field = OpenTheFieldDialog("panels-field-empty");
    const Opener typed = [field](DialogPressScene& scene)
    {
        field(scene);
        static_cast<void>(scene.PlayThePress(TypeText("Mana"), "typed"));
    };
    cases.push_back(CaseOf("panels-field-empty type-then-enter", typed, KeyPress(Key::Enter), Answered));
}

// ---------------------------------------------------------------------------------------------------------------
// /move.

// The columns' width on the switch screen of the Left canvas and the rows' height (GameMoveWindow's own arithmetic).
struct MoveGeometry
{
    int width = 0;
    int rowHeight = 0;
};

MoveGeometry GeometryOf(Core::PixelSize screen)
{
    const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
    const Core::PixelSize switchScreen = layout.SwitchScreen(Render::Canvas::Left);
    const int design = Render::DesignWidthFor(switchScreen.width);
    const int designed = design == 640 ? 0xbe : design == 800 ? 0xaa : design == 1024 ? 0x96 : 0x82;
    const auto step = static_cast<std::uint32_t>(Render::Text::FontStepFor(layout));
    const int row = static_cast<int>(Render::ReferenceFromPixelsX(step, layout.CanvasArea(Render::Canvas::Left)));
    return MoveGeometry{.width = Render::AtPixelSizeOf(designed, design, switchScreen), .rowHeight = row + 2};
}

// The window reads the mouse on the Left canvas (ADR 0031), whose units are not the Hud's on a wide screen.
Box OnTheLeft(Box box)
{
    box.canvas = Render::Canvas::Left;
    return box;
}

// Row `row` of the six destinations, x from 3 to width - 3 and y from (row + 1) rows + 0x1a.
Box MoveRowBox(Core::PixelSize screen, int row)
{
    const MoveGeometry geometry = GeometryOf(screen);
    return OnTheLeft(BoxOfSize(3, geometry.rowHeight * (row + 1) + 0x1a, geometry.width - 5, geometry.rowHeight));
}

// The bottom row: from bottom - row - 6, with bottom = six rows + 0x3c.
Box MoveCloseBox(Core::PixelSize screen)
{
    const MoveGeometry geometry = GeometryOf(screen);
    const int bottom = 6 * geometry.rowHeight + 0x3c;
    return OnTheLeft(BoxOfSize(3, bottom - geometry.rowHeight - 6, geometry.width - 5, geometry.rowHeight));
}

void AddTheMoveWindow(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    const Opener open = OpenState("move");
    // M opens the window (the overlay mode 4) and, pressed again, closes it.
    const Opener closed = [](DialogPressScene& scene)
    {
        scene.OpenTheState("move");
        scene.World().Panels().overlayMode = 0;
    };
    cases.push_back(CaseOf("move key-m opens", closed, KeyPress(Key::M), Reach{.line = "overlay=4"}));
    cases.push_back(CaseOf("move key-m closes", open, KeyPress(Key::M), Reach{.line = "overlay=0"}));
    // The first destination passes (level 40, 500 zen): its click says the /move command with its name and closes. The
    // second wants level 50, the third 1000 zen: nothing happens. The bottom row closes.
    std::vector<PressCase> allowed = EdgeCases("move row-allowed", open, MoveRowBox(screen, 0), screen,
                                               Reach{.sent = {"43616d706f"}, .line = "overlay=0"}, false);
    OutsideShows(allowed, "overlay=4");
    Append(cases, std::move(allowed));
    for (const int denied : {1, 2})
    {
        std::vector<PressCase> edges =
            EdgeCases(std::format("move row-denied-{}", denied), open, MoveRowBox(screen, denied), screen,
                      Reach{.noPacket = true, .line = "overlay=4"}, false);
        // The rows touch: the row above the second is the allowed one, the one under the third is the fourth's
        // (allowed).
        WithoutEdges(edges, {denied == 1 ? "top-out" : "bottom-out"});
        Append(cases, std::move(edges));
    }
    std::vector<PressCase> close = EdgeCases("move row-close", open, MoveCloseBox(screen), screen,
                                             Reach{.noPacket = true, .line = "overlay=0"}, false);
    OutsideShows(close, "overlay=4");
    Append(cases, std::move(close));
    // Outside the window the click goes to the world and the window stays.
    cases.push_back(CaseOf("move outside-right", open, ClickAt(MiddlePixelOf(BoxOfEdges(600, 300, 700, 400), screen)),
                           Reach{.line = "overlay=4"}));
}
} // namespace

std::vector<PressCase> PanelAndMoveCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    AddTheButtonSets(cases);
    AddTheKeys(cases);
    AddTheTimers(cases);
    AddTheFields(cases);
    AddTheMoveWindow(cases, screen);
    return cases;
}
} // namespace Client::Tests
