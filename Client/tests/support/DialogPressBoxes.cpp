#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Tables/DialogTable.h"
#include "Ui/GameDialogs.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The boxes with rows: 0x8a (the OK), 0x8c (the arrows), 0x8d (the answers) and the event boxes (0x8b, 0x97, 0x9b).
namespace Client::Tests
{
namespace
{
using Input::Key;

// 0x62d756: the OK of the message box, button + (0xd5, 0x3c) up to + its size, edges included.
Box MessageOkBox()
{
    return BoxOfEdges(0x47 + 0xd5, 0x8c + 0x3c, 0x47 + 0x46 + 0xd5, 0x8c + 0x15 + 0x3c);
}

// 0x62d7eb: the arrows, edges included.
Box PreviousArrowBox()
{
    return BoxOfEdges(0xf9, 0xca, 0x108, 0xde);
}
Box NextArrowBox()
{
    return BoxOfEdges(0x179, 0xca, 0x188, 0xde);
}

void AddTheMessageBox(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    for (const std::string state : {"message-1-rows", "message-2-rows", "message-7-rows"})
    {
        const Opener open = OpenState(state);
        Append(cases, EdgeCases(state + " ok", open, MessageOkBox(), screen, Closes(true), true));
        cases.push_back(CaseOf(state + " enter", open, KeyPress(Key::Enter), Closed()));
        cases.push_back(CaseOf(state + " escape", open, KeyPress(Key::Escape), Reach{.open = 0x8a}));
    }
}

// One arrow at a page: what the press leaves in the page, at the middle of the box and at its four edges.
void AddAnArrow(std::vector<PressCase>& cases, const std::string& state, const std::string& arrow, const Box& box,
                Core::PixelSize screen, const std::string& before, const std::string& after)
{
    const Opener open = OpenState(state);
    std::vector<PressCase> edges = EdgeCases(std::format("{} {}", state, arrow), open, box, screen,
                                             Reach{.open = Ui::PagedDialog, .line = after}, false);
    OutsideShows(edges, before);
    Append(cases, std::move(edges));
    // Held 20 frames: the page changes once, with the press, and stays.
    cases.push_back(CaseOf(std::format("{} {} held-20", state, arrow), open, HeldAt(MiddleOf(box, screen), 20),
                           Reach{.open = Ui::PagedDialog, .line = after}));
}

void AddThePagedBox(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    // The left arrow goes back a page and stays at the first; the right one goes on and stays at the last (3).
    AddAnArrow(cases, "paged-first", "previous", PreviousArrowBox(), screen, "page=0/3", "page=0/3");
    AddAnArrow(cases, "paged-first", "next", NextArrowBox(), screen, "page=0/3", "page=1/3");
    AddAnArrow(cases, "paged-middle", "previous", PreviousArrowBox(), screen, "page=1/3", "page=0/3");
    AddAnArrow(cases, "paged-middle", "next", NextArrowBox(), screen, "page=1/3", "page=2/3");
    AddAnArrow(cases, "paged-last", "previous", PreviousArrowBox(), screen, "page=3/3", "page=2/3");
    AddAnArrow(cases, "paged-last", "next", NextArrowBox(), screen, "page=3/3", "page=3/3");
    for (const std::string state : {"paged-first", "paged-middle", "paged-last"})
    {
        cases.push_back(CaseOf(state + " enter", OpenState(state), KeyPress(Key::Enter), Closed()));
        cases.push_back(
            CaseOf(state + " escape", OpenState(state), KeyPress(Key::Escape), Reach{.open = Ui::PagedDialog}));
    }
}

// The dialogs 0x8d leads to: record 0 with three answers (the first closes, the second opens record 1, the third opens
// record 2) and records 1 and 2 with two. The step reads this table, as the opener does (hand-written, as Task 1's
// states).
Tables::DialogTable AnswersTable()
{
    Tables::DialogTable table(Tables::DialogCount);
    const auto write = [&table](std::size_t index, int answers, std::array<int, 3> next)
    {
        Tables::DialogRecord& record = table[index];
        const std::string text =
            std::format("Aviso numero 1 del servidor MU Aviso numero {} del servidor MU", index + 2);
        std::ranges::copy(text, record.text.begin());
        record.answerCount = answers;
        for (int answer = 0; answer < answers; ++answer)
        {
            const std::string line = std::format("Respuesta {} del dialogo {}", answer + 1, index);
            std::ranges::copy(line, record.answers[static_cast<std::size_t>(answer)].begin());
            record.next[static_cast<std::size_t>(answer)] = next[static_cast<std::size_t>(answer)];
        }
    };
    write(0, 3, {-1, 1, 2});
    write(1, 2, {-1, 0, -1});
    write(2, 2, {1, -1, -1});
    return table;
}

Opener OpenTheAnswers(std::size_t record)
{
    return [record](DialogPressScene& scene)
    {
        scene.UseTheDialogTable(AnswersTable());
        const Tables::DialogTable& table = scene.World().States().tables.dialogs;
        const auto opened = Ui::OpenTheAnswersDialog(scene.World().DialogBox(), scene.World().Dialogs(), &table,
                                                     &*scene.Data().text, static_cast<std::int32_t>(record));
        EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
    };
}

// 0x62d91d: the answer rows, x within 0x6a of 0x13f, from the box's top and the lines (2 here): 0x12 rows each.
Box AnswerBox(int answer, int answers)
{
    constexpr int Lines = 2;
    const int first = std::max(((7 - answers - Lines) * Ui::DialogLineStep) / 2 + 0x4c, Ui::AnswersDialogTopMinimum);
    const int top = first + Lines * Ui::DialogLineStep + answer * Ui::DialogLineStep;
    return BoxOfSize(Ui::AnswersCenterX - Ui::AnswersHalfWidth, top, 2 * Ui::AnswersHalfWidth + 1, Ui::DialogLineStep);
}

void AddTheAnswers(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    constexpr std::array<int, 3> Leads{-1, 1, 2};
    {
        for (int answer = 0; answer < 3; ++answer)
        {
            const std::string base = std::format("answers-3 answer-{}", answer);
            std::vector<PressCase> edges = EdgeCases(
                base, OpenTheAnswers(0), AnswerBox(answer, 3), screen,
                Reach{.open = Leads[static_cast<std::size_t>(answer)] < 0 ? 0 : Ui::AnswersDialog, .sound = true},
                false);
            // The rows touch: the top of one is the bottom of the one above and only the outer edges are outside.
            if (answer > 0)
                WithoutEdges(edges, {"top-out"});
            if (answer < 2)
                WithoutEdges(edges, {"bottom-out"});
            Append(cases, std::move(edges));
        }
    }
    cases.push_back(
        CaseOf("answers-3 enter", OpenTheAnswers(0), KeyPress(Key::Enter), Reach{.open = Ui::AnswersDialog}));
    cases.push_back(
        CaseOf("answers-3 escape", OpenTheAnswers(0), KeyPress(Key::Escape), Reach{.open = Ui::AnswersDialog}));
    // The answer that leads to a dialog with answers, and the one of that dialog that leads back.
    cases.push_back(CaseOf(
        "answers-3 second-then-back",
        [](DialogPressScene& scene)
        {
            OpenTheAnswers(0)(scene);
            static_cast<void>(scene.PlayThePress(ClickAt(MiddleOf(AnswerBox(1, 3), scene.Screen())), "second"));
        },
        ClickAt(MiddleOf(AnswerBox(1, 2), screen)), Reach{.open = Ui::AnswersDialog}));
}

// The OK of a results box, where the packet's opener put it: button + (0xd5, 0x3c), edges included.
BoxOfTheScene ResultOkBox()
{
    return [](DialogPressScene& scene)
    {
        const Ui::DialogButton& ok = scene.World().DialogBox().buttons[0];
        return BoxOfEdges(ok.x + 0xd5, ok.y + 0x3c, ok.x + ok.width + 0xd5, ok.y + ok.height + 0x3c);
    };
}

// One results box of each event's packet: the edges of its OK, Enter and Esc; the other results, the OK's middle.
void AddTheEventBoxes(std::vector<PressCase>& cases)
{
    struct Result
    {
        const char* state;
        int id;
        bool edges;
    };
    constexpr std::array<Result, 6> Results{{{"event-8b-devil-square", 0x8b, true},
                                             {"event-8b-devil-square-1-record", 0x8b, false},
                                             {"event-97-blood-castle-won", 0x97, true},
                                             {"event-97-blood-castle-lost", 0x97, false},
                                             {"event-9b-chaos-castle-won", 0x9b, true},
                                             {"event-9b-chaos-castle-lost", 0x9b, false}}};
    for (const Result& result : Results)
    {
        const std::string state = result.state;
        const Opener open = OpenState(state);
        if (result.edges)
            Append(cases, LateEdgeCases(state + " ok", open, ResultOkBox(), Closes(true), true));
        else
            cases.push_back(LateMiddleCase(state + " ok-middle", open, ResultOkBox(), Closes(true)));
        cases.push_back(CaseOf(state + " enter", open, KeyPress(Key::Enter), Closed()));
        cases.push_back(CaseOf(state + " escape", open, KeyPress(Key::Escape), Reach{.open = result.id}));
    }
}

// A dialog asked for while the message box is open waits (0x7d3a110) and takes its place; the trade's (0x78) does not
// wait: it takes the place at once.
void AddTheWaitingDialogs(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    constexpr int Party = 0x77;
    constexpr int Trade = 0x78;
    const Box yes = BoxOfSize(0xea, 0x62, 0x46, 0x15);
    const Box no = BoxOfSize(0x14e, 0x62, 0x46, 0x15);
    const Opener box = OpenState("message-1-rows");
    const Opener waiting = ThenTheRequest(box, OpenTheParty(), Ui::MessageBoxDialog, Party);
    cases.push_back(MiddleCase("waiting-8a-77 ok", waiting, MessageOkBox(), screen,
                               Reach{.open = Party, .waiting = 0, .noPacket = true, .sound = true}));
    const Opener replaced = ThenTheClick(waiting, Fixed(MessageOkBox()), Party, 0);
    cases.push_back(MiddleCase("waiting-8a-77 then-yes", replaced, yes, screen,
                               Reach{.open = 0, .waiting = 0, .sent = {"c10641018456"}, .sound = true}));
    cases.push_back(MiddleCase("waiting-8a-77 then-no", replaced, no, screen,
                               Reach{.open = 0, .waiting = 0, .sent = {"c10641008456"}, .sound = true}));
    const Opener forced = ThenTheRequest(box, OpenTheTrade(), Trade, 0);
    cases.push_back(MiddleCase("forced-78 over-8a yes", forced, yes, screen,
                               Reach{.open = 0, .waiting = 0, .sent = {"c1043701"}, .sound = true}));
    const Opener forcedOverBoth = ThenTheRequest(waiting, OpenTheTrade(), Trade, Party);
    cases.push_back(MiddleCase("forced-78 over-8a-with-77-waiting yes", forcedOverBoth, yes, screen,
                               Reach{.open = Party, .waiting = 0, .sent = {"c1043701"}, .sound = true}));
}
} // namespace

std::vector<PressCase> BoxCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    AddTheMessageBox(cases, screen);
    AddThePagedBox(cases, screen);
    AddTheAnswers(cases, screen);
    AddTheEventBoxes(cases);
    AddTheWaitingDialogs(cases, screen);
    return cases;
}
} // namespace Client::Tests
