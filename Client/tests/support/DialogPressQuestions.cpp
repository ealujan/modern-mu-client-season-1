#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/WorldState.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Social/SocialState.h"
#include "Ui/GameDialogs.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The questions: the warnings (0x94, 0x96, 0x98, 0x99, 0xa3), the luck question (0xa8), the chaos castle and bless
// questions (0x9a, 0xa9, 0xaa), the shop's box (0x91) and the confirm box (0x9c).
namespace Client::Tests
{
namespace
{
using Input::Key;

constexpr int WarningButtonsX = 0xd5;
constexpr int WarningButtonsY = 0x64;
constexpr int ServerTimeButtonsY = 0xd2;

// 0x6282dc: a button of the warnings, from the box of its opener: x + 0xd5 to x + width + 0xd5 and y + top to y +
// height + top, edges included (the jewel mix question, 0xa3, has its buttons lower).
Box WarningButton(const Ui::DialogButton& button, int id)
{
    const int top = id == Ui::ServerTimeDialog ? ServerTimeButtonsY : WarningButtonsY;
    return BoxOfEdges(button.x + WarningButtonsX, button.y + top, button.x + button.width + WarningButtonsX,
                      button.y + button.height + top);
}

BoxOfTheScene ButtonOf(std::size_t index)
{
    return [index](DialogPressScene& scene)
    {
        const Ui::DialogBoxState& box = scene.World().DialogBox();
        return WarningButton(index < 2 ? box.buttons[index] : box.thirdButton, scene.World().Dialogs().current);
    };
}

// The yes and the no of one warning: each edge, Enter and Esc.
void AddAWarning(std::vector<PressCase>& cases, const std::string& state, const Reach& yes, const Reach& no)
{
    const Opener open = OpenState(state);
    Append(cases, LateEdgeCases(state + " yes", open, ButtonOf(0), yes, true));
    Append(cases, LateEdgeCases(state + " no", open, ButtonOf(1), no, true));
    cases.push_back(CaseOf(state + " enter", open, KeyPress(Key::Enter), EnterGoesToTheChat()));
    // Esc is the no.
    Reach escape = no;
    escape.lights = false;
    cases.push_back(CaseOf(state + " escape", open, KeyPress(Key::Escape), escape));
}

// The yes and the no in the middle of their buttons, for the variations of a warning.
void AddTheAnswers(std::vector<PressCase>& cases, const std::string& state, const Reach& yes, const Reach& no)
{
    const Opener open = OpenState(state);
    cases.push_back(LateMiddleCase(state + " yes", open, ButtonOf(0), yes));
    cases.push_back(LateMiddleCase(state + " no", open, ButtonOf(1), no));
}

// What a button reaches: the dialog closed with `answer` left in 0x6c932e (0x1 the yes, 0x2 the no), and what it sends.
Reach Answered(const char* answer, std::vector<std::string> sent = {})
{
    Reach reach{.open = 0, .sent = std::move(sent), .sound = true};
    if (answer[0] != '\0')
        reach.line = std::string("answer=") + answer;
    return reach;
}

void AddTheWarnings(std::vector<PressCase>& cases)
{
    // 0x94: the purchase and the trade's change: the yes of kinds 1 to 3 sends (C1 33, C1 86, C1 3C), kind 4's only
    // closes, and the others leave the answer.
    AddAWarning(cases, "warning-94-kind-0", Answered("0x1"), Answered("0x2"));
    AddTheAnswers(cases, "warning-94-kind-1", Answered("", {"c1043300"}), Answered(""));
    AddTheAnswers(cases, "warning-94-kind-2", Answered("", {"c1048600"}), Answered(""));
    AddTheAnswers(cases, "warning-94-kind-3", Answered("", {"c1043c01"}), Answered(""));
    AddTheAnswers(cases, "warning-94-kind-4", Answered(""), Answered("0x2"));
    for (const int kind : {5, 6})
        AddTheAnswers(cases, std::format("warning-94-kind-{}", kind), Answered("0x1"), Answered("0x2"));
    // 0x96: the yes opens the luck question (0xa8), the no closes.
    AddAWarning(cases, "warning-96-kind-0", Reach{.open = 0xa8, .sound = true}, Answered(""));
    for (int kind = 1; kind <= 6; ++kind)
        AddTheAnswers(cases, std::format("warning-96-kind-{}", kind), Reach{.open = 0xa8, .sound = true}, Answered(""));
    for (const int id : {0x98, 0x99})
    {
        AddAWarning(cases, std::format("warning-{:02x}-kind-0", id), Answered("0x1"), Answered("0x2"));
        for (int kind = 1; kind <= 6; ++kind)
            AddTheAnswers(cases, std::format("warning-{:02x}-kind-{}", id, kind), Answered("0x1"), Answered("0x2"));
    }
    // 0xa3: the jewel mix question: the yes asks for the mix (C1 BC) and waits (0xa5), the no goes back to the choice
    // (0xa2).
    const Reach mix{.open = 0xa5, .sent = {"c106bc00ffff"}, .sound = true, .line = "answer=0x1"};
    const Reach back{.open = 0xa2, .sound = true, .line = "answer=0x2"};
    AddAWarning(cases, "question-a3-kind-0", mix, back);
    for (const int kind : {3, 4})
        AddTheAnswers(cases, std::format("question-a3-kind-{}", kind), mix, back);
}

// The mix question with a dialog waiting: the yes closes it, the waiting one opens and the wait (0xa5) waits.
void AddTheWaitingQuestion(std::vector<PressCase>& cases)
{
    constexpr int Question = 0xa3;
    constexpr int Party = 0x77;
    constexpr int Wait = 0xa5;
    const Box yes = BoxOfSize(0xea, 0x62, 0x46, 0x15);
    const Opener waiting = ThenTheRequest(OpenState("question-a3-kind-0"), OpenTheParty(), Question, Party);
    cases.push_back(LateMiddleCase("waiting-question-a3-77 yes", waiting, ButtonOf(0),
                                   Reach{.open = Party, .waiting = Wait, .sent = {"c106bc00ffff"}, .sound = true}));
    cases.push_back(LateMiddleCase("waiting-question-a3-77 then-yes", ThenTheClick(waiting, ButtonOf(0), Party, Wait),
                                   Fixed(yes),
                                   Reach{.open = Wait, .waiting = 0, .sent = {"c10641018456"}, .sound = true}));
}

void AddTheOtherQuestions(std::vector<PressCase>& cases)
{
    // 0x9a: the yes with an item (C1 AF 01) closes; without one it does nothing (and the dialog stays), the no closes.
    for (const int kind : {0, 3})
    {
        AddAWarning(cases, std::format("question-9a-item-ff-kind-{}", kind), Reach{.open = 0x9a, .noPacket = true},
                    Answered(""));
        AddAWarning(cases, std::format("question-9a-item-28-kind-{}", kind), Answered("", {"c106af01"}), Answered(""));
    }
    AddAWarning(cases, "question-a9-kind-0", Answered("", {"c106260c"}), Answered(""));
    AddAWarning(cases, "question-a9-kind-6", Answered(""), Answered(""));
    AddAWarning(cases, "question-aa", Answered("", {"c104d000"}), Answered(""));
    // The luck question has a third button; its three close it and only the third has no sound.
    const Opener luck = OpenState("question-a8");
    Append(cases, LateEdgeCases("question-a8 yes", luck, ButtonOf(0), Answered(""), false));
    Append(cases, LateEdgeCases("question-a8 no", luck, ButtonOf(1), Answered(""), false));
    Append(cases, LateEdgeCases("question-a8 third", luck, ButtonOf(2), Reach{.open = 0, .sound = false}, false));
    cases.push_back(CaseOf("question-a8 enter", luck, KeyPress(Key::Enter), EnterGoesToTheChat()));
    cases.push_back(CaseOf("question-a8 escape", luck, KeyPress(Key::Escape), Answered("")));
}

// 0x626112 and 0x626200: the shop's OK and cancel, edges included.
Box ShopOkBox()
{
    return BoxOfEdges(0xff, 0xa0, 0x133, 0xb0);
}
Box ShopCancelBox()
{
    return BoxOfEdges(0x14a, 0xa0, 0x17e, 0xb0);
}

// Nothing changed: the dialog is as it was and nothing was sent (a click outside the buttons of these boxes sounds).
Reach Stays(int id)
{
    return Reach{.open = id, .noPacket = true, .line = "answer=0xff"};
}

// What the shop's OK and cancel leave: the dialog closed (the one waiting open), the answer, no packet and no sound.
Reach Shop(const char* answer)
{
    return Reach{.open = 0, .waiting = 0, .noPacket = true, .line = std::string("answer=") + answer};
}

void AddTheShopBoxes(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    for (const std::string state : {"shop-title-empty", "shop-title-typed", "shop-price-empty", "shop-price-typed"})
    {
        const Opener open = OpenState(state);
        // The OK answers 1 with a title or a price and 2 with none; the cancel 2; a click out of them stays (and
        // sounds).
        const bool filled = state.ends_with("typed");
        const Reach ok = Shop(filled ? "0x1" : "0x2");
        std::vector<PressCase> okEdges = EdgeCases(state + " ok", open, ShopOkBox(), screen, ok, false);
        std::vector<PressCase> cancelEdges =
            EdgeCases(state + " cancel", open, ShopCancelBox(), screen, Shop("0x2"), false);
        OutsideReaches(okEdges, Stays(0x91));
        OutsideReaches(cancelEdges, Stays(0x91));
        Append(cases, std::move(okEdges));
        Append(cases, std::move(cancelEdges));
        cases.push_back(CaseOf(state + " enter", open, KeyPress(Key::Enter), ok));
        cases.push_back(CaseOf(state + " escape", open, KeyPress(Key::Escape), Stays(0x91)));
    }
    cases.push_back(CaseOf("shop-title-empty type", OpenState("shop-title-empty"), TypeText("Mi tienda"),
                           Reach{.open = 0x91, .noPacket = true, .line = "edits=9,0"}));
    cases.push_back(CaseOf("shop-price-empty type", OpenState("shop-price-empty"), TypeText("12345"),
                           Reach{.open = 0x91, .noPacket = true, .line = "edits=5,0"}));
}

// 0x471956: the buttons are in the row from h + 140 to h + 156, h the lines' height at this screen, with x edges
// included.
BoxOfTheScene ConfirmButton(int left, int right)
{
    return [left, right](DialogPressScene& scene)
    {
        const auto lines = static_cast<int>(scene.World().States().social.confirmBox.lines.size());
        const int step = Render::Text::FontStepFor(Render::ScreenLayout::For(scene.Screen())) + 2;
        const int top = step * lines + 140;
        return BoxOfEdges(left, top, right, top + 16);
    };
}

// The confirm box leaves a click outside its buttons to the world (one under the box talks to the NPC there: C1 31 and
// C1 99): the dialog stays and that is all it asserts.
Reach Open(int id)
{
    return Reach{.open = id, .line = "answer=0xff"};
}

void AddTheConfirmBoxes(std::vector<PressCase>& cases)
{
    // The yes asks to open the shop (C1 3F 02 and the title) and closes; the no only closes; a click out of them stays.
    const Reach yes{.open = 0, .sent = {"c1283f02"}};
    const Reach no{.open = 0, .noPacket = true};
    for (const std::string state :
         {"confirm-two-buttons-1-row", "confirm-two-buttons-2-rows", "confirm-two-buttons-5-rows"})
    {
        const Opener open = OpenState(state);
        std::vector<PressCase> yesEdges = LateEdgeCases(state + " yes", open, ConfirmButton(0xff, 0x133), yes, true);
        std::vector<PressCase> noEdges = LateEdgeCases(state + " no", open, ConfirmButton(0x14a, 0x17e), no, true);
        OutsideReaches(yesEdges, Open(0x9c));
        OutsideReaches(noEdges, Open(0x9c));
        Append(cases, std::move(yesEdges));
        Append(cases, std::move(noEdges));
    }
    const Opener one = OpenState("confirm-one-button");
    std::vector<PressCase> okEdges =
        LateEdgeCases("confirm-one-button ok", one, ConfirmButton(0x127, 0x15b), yes, true);
    OutsideReaches(okEdges, Open(0x9c));
    Append(cases, std::move(okEdges));
    // The lone OK's place on a box with two buttons and the yes' place on one with one or none: no button there.
    cases.push_back(LateMiddleCase("confirm-one-button yes-place", one, ConfirmButton(0xff, 0x133), Open(0x9c)));
    cases.push_back(LateMiddleCase("confirm-two-buttons-2-rows ok-place", OpenState("confirm-two-buttons-2-rows"),
                                   ConfirmButton(0x127, 0x15b), Open(0x9c)));
    cases.push_back(LateMiddleCase("confirm-no-buttons middle", OpenState("confirm-no-buttons"),
                                   ConfirmButton(0xff, 0x133), Open(0x9c)));
    for (const std::string state : {"confirm-two-buttons-2-rows", "confirm-one-button"})
    {
        cases.push_back(CaseOf(state + " enter", OpenState(state), KeyPress(Key::Enter), Open(0x9c)));
        cases.push_back(CaseOf(state + " escape", OpenState(state), KeyPress(Key::Escape), Open(0x9c)));
    }
}
} // namespace

std::vector<PressCase> QuestionCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    AddTheWarnings(cases);
    AddTheOtherQuestions(cases);
    AddTheWaitingQuestion(cases);
    AddTheShopBoxes(cases, screen);
    AddTheConfirmBoxes(cases);
    return cases;
}
} // namespace Client::Tests
