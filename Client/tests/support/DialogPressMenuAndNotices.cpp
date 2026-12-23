#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <utility>
#include <vector>

// The Esc menu, the generic OKs, the requests (0x77, 0x78, 0x7f), the number boxes (0x7d, 0x95) and the money box
// (0x73): the first group of the dialogs' presses.
namespace Client::Tests
{
namespace
{
using Input::Key;

// 0x623fe8..0x62400d: x in [0x104, 0x17c) and y in [(6 + 3i) * 10, + 0x16), edges included on the left and top only.
Box MenuRowBox(int row)
{
    return BoxOfSize(0x104, (6 + 3 * row) * 10, 0x17c - 0x104, 0x16);
}

// The options panel as the menu's fourth row leaves it (the step after the click opens it).
Opener OpenTheOptions()
{
    return [](DialogPressScene& scene)
    {
        scene.OpenTheState("menu-open");
        static_cast<void>(scene.PlayThePress(ClickAt(MiddleOf(MenuRowBox(3), scene.Screen())), "row-3"));
        EXPECT_TRUE(scene.DocumentOpen("opciones"));
    };
}

} // namespace

std::vector<PressCase> MenuCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    const Opener open = OpenState("menu-open");
    for (int row = 0; row < 5; ++row)
    {
        Reach reach = Closes(true);
        // C1 05 F1 02 x: the logout order (0 the exit, 2 the other server, 1 the other character) after the options (F3
        // 30).
        constexpr std::array<const char*, 3> Orders{"c105f10200", "c105f10202", "c105f10201"};
        if (row < 3)
            reach.sent = {"c11cf330", Orders[static_cast<std::size_t>(row)]};
        else
            reach.noPacket = true;
        std::vector<PressCase> edges =
            EdgeCases(std::format("menu-row-{}", row), open, MenuRowBox(row), screen, reach, true);
        // The logout orders leave the scene closing and the options row leaves its panel open: the scene is built again
        // after each.
        for (PressCase& edge : edges)
            edge.spoilsTheScene = row < 4 && edge.reach.open.has_value();
        Append(cases, std::move(edges));
    }
    // The gap between two rows and the corner of the screen: nothing.
    cases.push_back(CaseOf("menu-between-rows", open,
                           ClickAt(MiddleOf(BoxOfSize(0x104, 60 + 22, 0x17c - 0x104, 8), screen)),
                           Reach{.nothing = true}));
    cases.push_back(CaseOf("menu-escape-closes", open, KeyPress(Key::Escape), Closes(true)));
    // Enter is not the menu's: it stays.
    cases.push_back(CaseOf("menu-enter stays", open, KeyPress(Key::Enter),
                           Reach{.open = 0x6e, .waiting = 0, .noPacket = true, .line = "dialog=0x6e "}));
    // Esc closes the panel the menu asked for, as it closed dialog 0x93.
    cases.push_back(CaseOf("menu-row-3 options escape-closes", OpenTheOptions(), KeyPress(Key::Escape),
                           Reach{.open = 0, .waiting = 0, .line = "options=0"}));
    cases.back().spoilsTheScene = true;
    return cases;
}

namespace
{
using Input::Key;

constexpr std::array<int, 17> GenericOkIds{0x70, 0x6f, 0x1a, 0x1c, 0x87, 0x88, 0x8f, 0x72, 0x79,
                                           0x7a, 0x7e, 0x74, 0x75, 0x85, 0x86, 0x89, 0x90};
constexpr std::array<int, 4> QuittingIds{0x70, 0x6f, 0x1a, 0x1c};

// 0x6263df: the OK, x in [0x11c, 0x162) and y in [0x62, 0x77) of the Hud canvas.
Box OkBox()
{
    return BoxOfSize(0x11c, 0x62, 0x162 - 0x11c, 0x77 - 0x62);
}

bool Quits(int id)
{
    return std::ranges::find(QuittingIds, id) != QuittingIds.end();
}
} // namespace

std::vector<PressCase> OkCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    for (const int id : GenericOkIds)
    {
        const std::string base = std::format("ok-{:02x}", id);
        const Opener open = OpenState(base);
        // The four that close the game ask for it (WM_DESTROY, not run) and close; the others close.
        const Reach reach = Quits(id) ? Reach{.open = 0, .line = "quit=1,0,0"} : Closed();
        Append(cases, EdgeCases(base, open, OkBox(), screen, reach, true));
        cases.push_back(CaseOf(base + " enter", open, KeyPress(Key::Enter), reach));
        // Esc is not the OK's: the dialog stays and sends nothing.
        cases.push_back(CaseOf(base + " escape", open, KeyPress(Key::Escape), Reach{.open = id, .noPacket = true}));
    }
    return cases;
}

std::vector<PressCase> MenuAndNoticeCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases = MenuCases(screen);
    Append(cases, OkCases(screen));
    Append(cases, RequestCases(screen));
    Append(cases, NumberAndMoneyCases(screen));
    return cases;
}
} // namespace Client::Tests
