#include "support/GuiScenes.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Tables/ItemCode.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"

#include <array>
#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The chaos box mode (0x8e) and the jewel mix: the menu (0xa1), the choice (0xa2), the unmix (0xa4, with its list) and
// the result (0xa6). The step and the draw do not use the same boxes in 0x8e (the step's from 180, the draw's from 190)
// and 0xa2 (the kinds' step from 245 + 80k, the draw's from 235 + 90k): each box is pressed at both.
namespace Client::Tests
{
namespace
{
using Input::Key;

// 0x625910: the step's button `mode`, 150 × 35 from y 180 + 85 mode, edges included; 0x62e65c: the draw's from 190.
Box ModeStepBox(int mode)
{
    return BoxOfEdges(245, 180 + 85 * mode, 395, 180 + 85 * mode + 35);
}
Box ModeDrawBox(int mode)
{
    return BoxOfEdges(245, 190 + 85 * mode, 395, 190 + 85 * mode + 35);
}

// What the chaos box mode (0x7d3a114) says: the opener leaves it at -1 (the game starts at 0, which a press on the
// first button could not tell from nothing).
Opener OpenTheChaosMode()
{
    return [](DialogPressScene& scene)
    {
        scene.OpenTheState("chaos-mode");
        scene.World().States().chaosMix.chaosMixMode = -1;
    };
}

void AddTheChaosModes(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    const Opener open = OpenTheChaosMode();
    for (int mode = 0; mode < 2; ++mode)
    {
        const std::string base = std::format("chaos-mode button-{}", mode);
        const Reach chosen{.open = 0, .waiting = 0, .line = std::format("mix={} ", mode)};
        std::vector<PressCase> step = EdgeCases(base + " step", open, ModeStepBox(mode), screen, chosen, false);
        OutsideShows(step, "mix=-1 ");
        Append(cases, std::move(step));
        // The draw's edges, hovered: what it lights.
        std::vector<PressCase> drawEdges =
            EdgeCases(base + " draw", open, ModeDrawBox(mode), screen, Reach{.nothing = true}, true);
        AsHovers(drawEdges);
        Append(cases, std::move(drawEdges));
        // The same edges clicked: the step takes the ones in its own box, which is 10 above the draw's.
        std::vector<PressCase> clicks = EdgeCases(base + " draw-click", open, ModeDrawBox(mode), screen, chosen, false);
        OutsideShows(clicks, "mix=-1 ");
        ReachOf(clicks, "top-out", chosen);
        // The draw's bottom is 10 under the step's.
        ReachOf(clicks, "bottom-in", Reach{.open = 0x8e, .noPacket = true, .line = "mix=-1 "});
        Append(cases, std::move(clicks));
    }
    cases.push_back(CaseOf("chaos-mode enter", open, KeyPress(Key::Enter), Reach{.open = 0x8e, .line = "mix=-1 "}));
    cases.push_back(CaseOf("chaos-mode escape", open, KeyPress(Key::Escape), Reach{.open = 0x8e, .line = "mix=-1 "}));
}

Box MenuButtonBox(int button)
{
    return BoxOfEdges(245, 190 + 65 * button, 395, 190 + 65 * button + 35);
}
Box MenuCancelBox()
{
    return BoxOfEdges(279, 320, 360, 345);
}

// The jewel mix as the menu leaves it: mode 0 (bundle) or 1 (undo), nothing chosen.
std::string JewelLine(int mode, int kind, int count)
{
    return std::format("jewel={}/{}/{}/", mode, kind, count);
}

void AddTheJewelMenu(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    const Opener open = OpenState("jewel-menu");
    for (int button = 0; button < 2; ++button)
    {
        const Reach chosen{.open = button == 0 ? 0xa2 : 0xa4, .line = JewelLine(button, 255, 255)};
        std::vector<PressCase> edges =
            EdgeCases(std::format("jewel-menu button-{}", button), open, MenuButtonBox(button), screen, chosen, true);
        OutsideShows(edges, JewelLine(0, 255, 255));
        Append(cases, std::move(edges));
    }
    // The cancel closes the window: the C1 03 31.
    std::vector<PressCase> cancel =
        EdgeCases("jewel-menu cancel", open, MenuCancelBox(), screen, Reach{.open = 0, .sent = {"c10331"}}, true);
    Append(cases, std::move(cancel));
    cases.push_back(CaseOf("jewel-menu enter", open, KeyPress(Key::Enter), Reach{.open = 0xa1, .noPacket = true}));
    cases.push_back(CaseOf("jewel-menu escape", open, KeyPress(Key::Escape), Reach{.open = 0xa1, .noPacket = true}));
}

// 0x625b59: the kinds' step boxes, from x 245 + 80k, 80 wide, y 185 to 210; the draw's from x 235 + 90k.
Box KindStepBox(int kind)
{
    return BoxOfEdges(245 + 80 * kind, 185, 245 + 80 * kind + 80, 210);
}
Box KindDrawBox(int kind)
{
    return BoxOfEdges(235 + 90 * kind, 185, 235 + 90 * kind + 80, 210);
}
// The bundles: the step's from x 245 to 395, the draw's from 235 to 405, y 225 + 45c, 35 high.
Box BundleStepBox(int count)
{
    return BoxOfEdges(245, 225 + 45 * count, 395, 225 + 45 * count + 35);
}
Box BundleDrawBox(int count)
{
    return BoxOfEdges(235, 225 + 45 * count, 405, 225 + 45 * count + 35);
}
Box ChoiceCancelBox()
{
    return BoxOfEdges(279, 365, 360, 390);
}

// The inventory with the 30 jewels of each kind (the mix counts them in the 64 cells; no opener puts them there).
Opener OpenTheChoice(const std::string& state, bool withJewels)
{
    return [state, withJewels](DialogPressScene& scene)
    {
        scene.OpenTheState(state);
        if (!withJewels)
            return;
        auto& cells = scene.World().Inventory().cells;
        for (std::size_t cell = 0; cell < cells.size(); ++cell)
            cells[cell].id = Tables::Word(cell < 30 ? Tables::ItemCodes::JewelOfBless : Tables::ItemCodes::JewelOfSoul);
    };
}

// The kind a click at one of the draw's edges chooses: the step's boxes say it, the first kind's where they touch.
std::optional<int> KindClickedAt(const Box& drawn, std::string_view side)
{
    int x = (drawn.x.low + drawn.x.high) / 2;
    int y = (drawn.y.low + drawn.y.high) / 2;
    if (side.starts_with("left"))
        x = side.ends_with("-in") ? drawn.x.low : drawn.x.low - 1;
    else if (side.starts_with("right"))
        x = side.ends_with("-in") ? drawn.x.high : drawn.x.high + 1;
    else if (side.starts_with("top"))
        y = side.ends_with("-in") ? drawn.y.low : drawn.y.low - 1;
    else
        y = side.ends_with("-in") ? drawn.y.high : drawn.y.high + 1;
    for (int kind = 0; kind < 2; ++kind)
    {
        const Box step = KindStepBox(kind);
        if (x >= step.x.low && x <= step.x.high && y >= step.y.low && y <= step.y.high)
            return kind;
    }
    return std::nullopt;
}

// The draw's edges clicked: each chooses the kind of the step's box under it, or nothing.
void AddTheDrawClicks(std::vector<PressCase>& cases, const std::string& base, const Opener& open, int kind,
                      Core::PixelSize screen)
{
    std::vector<PressCase> clicks = EdgeCases(base, open, KindDrawBox(kind), screen, Reach{.nothing = true}, false);
    for (const std::string_view side :
         {"left-in", "left-out", "right-in", "right-out", "top-in", "top-out", "bottom-in", "bottom-out"})
    {
        const std::optional<int> chosen = KindClickedAt(KindDrawBox(kind), side);
        ReachOf(clicks, side,
                chosen ? Reach{.open = 0xa2, .line = JewelLine(0, *chosen, 255)} : Reach{.nothing = true});
    }
    Append(cases, std::move(clicks));
}

void AddAKindChoice(std::vector<PressCase>& cases, const std::string& state, int kind, int was, Core::PixelSize screen)
{
    const Opener open = OpenTheChoice(state, false);
    const std::string base = std::format("{} kind-{}", state, kind);
    const Reach chosen{.open = 0xa2, .line = JewelLine(0, kind, 255)};
    // The kinds light when the mouse is over them unless they are the chosen one.
    const bool lit = was != kind;
    std::vector<PressCase> step = EdgeCases(base + " step", open, KindStepBox(kind), screen, chosen, false);
    OutsideShows(step, JewelLine(0, was, 255));
    // The kinds touch at x 325: that column is the first one's (it is tried first) and the one after it the second's.
    if (kind == 0)
        WithoutEdges(step, {"right-out"});
    else
        WithoutEdges(step, {"left-in", "left-out"});
    Append(cases, std::move(step));
    std::vector<PressCase> drawEdges =
        EdgeCases(base + " draw", open, KindDrawBox(kind), screen, Reach{.nothing = true}, lit);
    AsHovers(drawEdges);
    Append(cases, std::move(drawEdges));
    AddTheDrawClicks(cases, base + " draw-click", open, kind, screen);
}

void AddTheCounts(std::vector<PressCase>& cases, const std::string& state, int kind, Core::PixelSize screen)
{
    for (int count = 0; count < 3; ++count)
    {
        const std::string base = std::format("{} bundle-{}", state, count);
        const int jewels = 10 * (count + 1);
        // With the jewels the question (0xa3) opens with them; without, the chat says they are missing and the choice
        // starts again (the jewel is forgotten).
        const Opener with = OpenTheChoice(state, true);
        const Opener without = OpenTheChoice(state, false);
        const bool chosen = kind != 255;
        const Reach asked = chosen ? Reach{.open = 0xa3, .line = JewelLine(0, kind, jewels)}
                                   : Reach{.open = 0xa2, .line = JewelLine(0, 255, 255)};
        std::vector<PressCase> step =
            EdgeCases(base + " with-jewels step", with, BundleStepBox(count), screen, asked, false);
        OutsideShows(step, JewelLine(0, kind, 255));
        Append(cases, std::move(step));
        Append(cases,
               EdgeCases(base + " without-jewels step", without, BundleStepBox(count), screen,
                         Reach{.open = 0xa2, .line = JewelLine(0, chosen ? 255 : 255, chosen ? jewels : 255)}, false));
        std::vector<PressCase> drawEdges =
            EdgeCases(base + " draw", with, BundleDrawBox(count), screen, Reach{.nothing = true}, chosen);
        AsHovers(drawEdges);
        Append(cases, std::move(drawEdges));
        // The draw's box is 10 units wider than the step's on each side, and as tall.
        std::vector<PressCase> clicks =
            EdgeCases(base + " draw-click", with, BundleDrawBox(count), screen, Reach{}, false);
        ReachOf(clicks, "left-in", Reach{.nothing = true});
        ReachOf(clicks, "right-in", Reach{.nothing = true});
        ReachOf(clicks, "top-in", asked);
        ReachOf(clicks, "bottom-in", asked);
        Append(cases, std::move(clicks));
    }
}

void AddTheJewelChoice(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    constexpr std::array<std::pair<const char*, int>, 3> States{
        {{"jewel-choice-none", 255}, {"jewel-choice-bless", 0}, {"jewel-choice-soul", 1}}};
    for (const auto& [state, kind] : States)
    {
        AddAKindChoice(cases, state, 0, kind, screen);
        AddAKindChoice(cases, state, 1, kind, screen);
        AddTheCounts(cases, state, kind, screen);
        const Opener open = OpenTheChoice(state, false);
        Append(cases, EdgeCases(std::string(state) + " cancel", open, ChoiceCancelBox(), screen,
                                Reach{.open = 0, .sent = {"c10331"}}, true));
        cases.push_back(CaseOf(std::string(state) + " enter", open, KeyPress(Key::Enter), Reach{.open = 0xa2}));
        cases.push_back(CaseOf(std::string(state) + " escape", open, KeyPress(Key::Escape), Reach{.open = 0xa2}));
    }
}

// 0x625f98: the OK of the result, edges included; it goes back to the choice (0xa2) or to the unmix (0xa4).
Box ResultBox()
{
    return BoxOfEdges(287, 170, 352, 195);
}

void AddTheJewelResults(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    for (const int mode : {0, 1})
    {
        const std::string state = std::format("jewel-result-mode-{}", mode);
        const Opener open = OpenState(state);
        std::vector<PressCase> ok =
            EdgeCases(state + " ok", open, ResultBox(), screen, Reach{.open = mode == 0 ? 0xa2 : 0xa4}, true);
        OutsideReaches(ok, Reach{.open = 0xa6});
        Append(cases, std::move(ok));
        cases.push_back(CaseOf(state + " enter", open, KeyPress(Key::Enter), Reach{.open = 0xa6}));
        cases.push_back(CaseOf(state + " escape", open, KeyPress(Key::Escape), Reach{.open = 0xa6}));
    }
}

// The unmix (0xa4): the kind, the bundles' list, its OK and its cancel. The step reads float boxes (x of .5 edges) and
// the list the draw placed (x 0xe4, y height + 0xf0), so the openers draw a frame before the presses read the boxes.
constexpr int ListRowHeight = 13;
constexpr int ListRowsBottom = 10;
constexpr int ListRowRise = 3;
constexpr int ArrowSize = 13;
constexpr int ArrowOffset = 8 - 21;

// 0x625d0c: the kind boxes, x from 235, 80 wide, y 160 to 185, floats compared with <=; on integer units a click on x
// 315 is the first kind's.
Box UnmixKindBox(int kind)
{
    return kind == 0 ? BoxOfEdges(235, 160, 315, 185) : BoxOfEdges(316, 160, 395, 185);
}
// 0x625f1f: the cancel before a kind is chosen, x 279.5 to 359.5 (units 280 to 359), y 200 to 225.
Box UnmixCloseBox()
{
    return BoxOfEdges(280, 200, 359, 225);
}

// The bundles in the inventory at the cells of the list (and three more for a kind click to fill the list with), with
// the dialog's kind and mode as the menu leaves them.
Opener OpenTheUnmix(const std::string& state, bool withBundles)
{
    return [state, withBundles](DialogPressScene& scene)
    {
        scene.OpenTheState(state);
        ChaosMix::JewelMixState& jewels = scene.World().States().chaosMix.jewels;
        // The jewel menu's unmix button sets the mode; Task 1's states leave the one the game starts with.
        jewels.mode = 1;
        if (withBundles)
        {
            auto& cells = scene.World().Inventory().cells;
            const Tables::ItemCode own =
                jewels.kind == 0 ? Tables::ItemCodes::JewelOfBlessPlus1 : Tables::ItemCodes::JewelOfSoulPlus1;
            for (const ChaosMix::JewelBundleList::Row& row : jewels.bundles.rows)
                cells[static_cast<std::size_t>(row.cell)].id = Tables::Word(own);
            cells[40].id = Tables::Word(Tables::ItemCodes::JewelOfBlessPlus1);
            cells[41].id = Tables::Word(Tables::ItemCodes::JewelOfSoulPlus1);
            cells[42].id = Tables::Word(Tables::ItemCodes::JewelOfBlessPlus1);
        }
        // The list's place is set by the draw, which the live boxes need.
        scene.Frame("list drawn");
    };
}

const ChaosMix::JewelBundleList& ListOf(DialogPressScene& scene)
{
    return scene.World().States().chaosMix.jewels.bundles;
}

int ShownRows(const ChaosMix::JewelBundleList& list)
{
    const int count = static_cast<int>(list.rows.size());
    return list.shownRows < count ? list.shownRows : count;
}

// Row `row` (0 is the first visible one, drawn at the bottom): [x, x + width - thumb + 1) x [y, y + 13).
BoxOfTheScene RowBox(int row)
{
    return [row](DialogPressScene& scene)
    {
        const ChaosMix::JewelBundleList& list = ListOf(scene);
        const int top = (ShownRows(list) - row) * ListRowHeight - list.height - ListRowsBottom + list.y - ListRowRise;
        return BoxOfSize(list.x, top, list.width - static_cast<int>(list.thumbWidth) + 1, ListRowHeight);
    };
}

// The arrows of the list's bar: 13 × 13 at x + 8 - 21 + width, the up one from y - height, the down one ending at y.
BoxOfTheScene ArrowBox(bool up)
{
    return [up](DialogPressScene& scene)
    {
        const ChaosMix::JewelBundleList& list = ListOf(scene);
        const int top = up ? list.y - list.height : list.y - ArrowSize;
        return BoxOfSize(list.x + ArrowOffset + list.width, top, ArrowSize, ArrowSize);
    };
}

// The whole list: x to x + width, y - height to y.
BoxOfTheScene ListBox()
{
    return [](DialogPressScene& scene)
    {
        const ChaosMix::JewelBundleList& list = ListOf(scene);
        return BoxOfSize(list.x, list.y - list.height, list.width, list.height);
    };
}

// 0x625dc3: the OK (x 234.5 to 314.5) and the cancel (324.5 to 404.5), y from height + 0xf0 + 10, 25 high.
BoxOfTheScene UnmixButtonBox(bool ok)
{
    return [ok](DialogPressScene& scene)
    {
        const int top = ListOf(scene).height + 0xf0 + 10;
        return ok ? BoxOfEdges(235, top, 314, top + 25) : BoxOfEdges(325, top, 404, top + 25);
    };
}

std::string ListLine(int scroll, int selection, int rows)
{
    return std::format("bundles={}/{}/{}", scroll, selection, rows);
}

void AddTheUnmixKinds(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    const Opener open = OpenTheUnmix("jewel-unmix-none", true);
    for (int kind = 0; kind < 2; ++kind)
    {
        // The two bless bundles or the soul one of the inventory fill the list.
        const Reach chosen{.open = 0xa4,
                           .line = std::format("jewel=1/{}/255/0/0 cell=-1 bundles=0/0/{}", kind, kind == 0 ? 2 : 1)};
        std::vector<PressCase> step =
            EdgeCases(std::format("jewel-unmix kind-{}", kind), open, UnmixKindBox(kind), screen, chosen, false);
        OutsideShows(step, "jewel=1/255/");
        // The boxes touch at x 315: that column is the first kind's.
        if (kind == 0)
            WithoutEdges(step, {"right-out"});
        else
            WithoutEdges(step, {"left-out"});
        Append(cases, std::move(step));
    }
    // Without bundles of the kind the chat says so and the choice starts again.
    const Opener empty = OpenTheUnmix("jewel-unmix-none", false);
    for (int kind = 0; kind < 2; ++kind)
    {
        cases.push_back(MiddleCase(std::format("jewel-unmix kind-{} no-bundles", kind), empty, UnmixKindBox(kind),
                                   screen, Reach{.open = 0xa4, .line = "jewel=1/255/255/"}));
    }
    // The cancel before a kind is chosen: the window closes (the C1 03 31).
    Append(cases, EdgeCases("jewel-unmix cancel-before-kind", open, UnmixCloseBox(), screen,
                            Reach{.open = 0, .sent = {"c10331"}}, true));
    cases.push_back(
        CaseOf("jewel-unmix-none enter", open, KeyPress(Key::Enter), Reach{.open = 0xa4, .noPacket = true}));
    cases.push_back(
        CaseOf("jewel-unmix-none escape", open, KeyPress(Key::Escape), Reach{.open = 0xa4, .noPacket = true}));
}

// The rows' presses: each row clicked (the list chooses it), the list's edges, the double click that asks for the row.
void AddTheUnmixRows(std::vector<PressCase>& cases, const std::string& state, int scroll, int chosen, int rows)
{
    const Opener open = OpenTheUnmix(state, true);
    const int shown = rows < 8 ? rows : 8;
    for (int row = 0; row < shown; ++row)
    {
        cases.push_back(LateMiddleCase(std::format("{} row-{}", state, row), open, RowBox(row),
                                       Reach{.open = 0xa4, .line = ListLine(scroll, scroll + 1 + row, rows)}));
    }
    // The first row's bottom and the last row's top are the list's, and a middle row's sides are its own: the first and
    // the last rows' sides share the bar's arrows. Each pressed one inside and one outside.
    const std::array<std::pair<int, std::string_view>, 3> sides{
        {{0, "bottom"}, {shown - 1, "top"}, {shown / 2, "left-right"}}};
    for (const auto& [row, which] : sides)
    {
        std::vector<PressCase> edges =
            LateEdgeCases(std::format("{} row-{} edge", state, row), open, RowBox(row),
                          Reach{.open = 0xa4, .line = ListLine(scroll, scroll + 1 + row, rows)}, false);
        OutsideShows(edges, ListLine(scroll, chosen, rows));
        std::erase_if(edges,
                      [which](const PressCase& edge)
                      {
                          const bool sideways = edge.name.find("left-") != std::string::npos ||
                                                edge.name.find("right-") != std::string::npos;
                          return which == "left-right" ? !sideways : edge.name.find(which) == std::string::npos;
                      });
        Append(cases, std::move(edges));
    }
    // The double click chooses the row and asks for its bundle: with the bundle in the inventory the question opens;
    // without it the chat says there is none and the choice starts again.
    cases.push_back(
        LateMiddleCase(std::format("{} row-1 double-click with-bundle", state), open, RowBox(1), Reach{.open = 0xa3}));
    cases.back().press.doubleClick = true;
    const Opener without = OpenTheUnmix(state, false);
    cases.push_back(LateMiddleCase(std::format("{} row-1 double-click without-bundle", state), without, RowBox(1),
                                   Reach{.open = 0xa4}));
    cases.back().press.doubleClick = true;
}

// The bar's arrows pressed once and held 20 frames, the wheel, the OK and the cancel.
// `scroll` is the first visible row the state starts at and `rows` how many there are (8 are visible).
void AddTheUnmixBar(std::vector<PressCase>& cases, const std::string& state, int scroll, int rows)
{
    const Opener open = OpenTheUnmix(state, true);
    for (const bool up : {true, false})
    {
        const std::string base = std::format("{} arrow-{}", state, up ? "up" : "down");
        const int last = rows > 8 ? rows - 8 : 0;
        const int once = up ? (scroll < last ? scroll + 1 : last) : (scroll > 0 ? scroll - 1 : 0);
        std::vector<PressCase> edges =
            LateEdgeCases(base, open, ArrowBox(up),
                          Reach{.open = 0xa4, .sound = true, .line = std::format("bundles={}/", once)}, false);
        OutsideShows(edges, std::format("bundles={}/", scroll));
        // The pixel left of the up arrow is on the top row, which it chooses; left of the down one there is a row only
        // with more than the eight shown.
        const int shown = rows < 8 ? rows : 8;
        if (up || rows > 8)
            ReachOf(edges, "left-out",
                    Reach{.open = 0xa4, .line = ListLine(scroll, up ? scroll + shown : scroll + 1, rows)});
        if (rows > 8)
        {
            // The bar's track starts where the up arrow ends (y 252) and ends where the down one starts (y 336): the
            // press on the arrow's last row also pages, and the one just outside it pages alone, without the sound.
            const Reach paged{.open = 0xa4, .line = std::format("bundles={}/", up ? last : 0)};
            ReachOf(edges, up ? "bottom-in" : "top-out", paged);
            if (up)
            {
                ReachOf(edges, "bottom-in", Reach{.open = 0xa4, .sound = true, .line = paged.line});
                ReachOf(edges, "bottom-out", paged);
            }
        }
        Append(cases, std::move(edges));
        // Held 20 frames the arrow scrolls on every step from the 17th: the list reaches its limit.
        PressCase held =
            LateMiddleCase(base + " held-20-frames", open, ArrowBox(up),
                           Reach{.open = 0xa4, .sound = true, .line = std::format("bundles={}/", up ? last : 0)});
        held.press.gesture = Gesture::Held;
        held.press.frames = 20;
        cases.push_back(std::move(held));
    }
    for (const float notches : {1.0f, -1.0f})
    {
        PressCase wheel = LateMiddleCase(
            std::format("{} wheel-{}", state, notches > 0 ? "up" : "down"), open, ListBox(),
            Reach{.open = 0xa4,
                  .line = std::format(
                      "bundles={}/",
                      notches > 0 ? (scroll + 3 < (rows > 8 ? rows - 8 : 0) ? scroll + 3 : (rows > 8 ? rows - 8 : 0))
                                  : (scroll > 3 ? scroll - 3 : 0))});
        wheel.press.gesture = Gesture::Wheel;
        wheel.press.notches = notches;
        cases.push_back(std::move(wheel));
    }
    // The OK asks for the chosen bundle (the question), the cancel closes the window (the C1 03 31).
    // Without a chosen row the OK does nothing. The draw lights these buttons with boxes of its own, so the edges are
    // not asserted as lit.
    const bool asks = state.find("unchosen") == std::string::npos;
    Append(cases, LateEdgeCases(state + " ok", open, UnmixButtonBox(true), Reach{.open = asks ? 0xa3 : 0xa4}, false));
    Append(cases,
           LateEdgeCases(state + " cancel", open, UnmixButtonBox(false), Reach{.open = 0, .sent = {"c10331"}}, false));
}

void AddTheJewelUnmixes(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    AddTheUnmixKinds(cases, screen);
    AddTheUnmixRows(cases, "jewel-unmix-soul-3-bundles-chosen", 0, 2, 3);
    AddTheUnmixRows(cases, "jewel-unmix-soul-12-bundles-scrolled", 2, 5, 12);
    AddTheUnmixBar(cases, "jewel-unmix-soul-3-bundles-chosen", 0, 3);
    AddTheUnmixBar(cases, "jewel-unmix-soul-12-bundles-scrolled", 2, 12);
    AddTheUnmixBar(cases, "jewel-unmix-soul-12-bundles-at-the-end", 4, 12);
    AddTheUnmixBar(cases, "jewel-unmix-soul-3-bundles-unchosen", 0, 3);
    AddTheUnmixBar(cases, "jewel-unmix-bless-3-bundles-chosen", 0, 3);
}

// The jewel menu with a dialog waiting: its button closes it, the waiting one opens and the next waits (OpenAfter); its
// cancel leaves the waiting one open.
void AddTheWaitingMix(std::vector<PressCase>& cases, Core::PixelSize screen)
{
    constexpr int Menu = 0xa1;
    constexpr int Choice = 0xa2;
    constexpr int Party = 0x77;
    const Box yes = BoxOfSize(0xea, 0x62, 0x46, 0x15);
    const Opener waiting = ThenTheRequest(OpenState("jewel-menu"), OpenTheParty(), Menu, Party);
    cases.push_back(MiddleCase("waiting-jewel-menu-77 button-0", waiting, MenuButtonBox(0), screen,
                               Reach{.open = Party, .waiting = Choice, .noPacket = true}));
    cases.push_back(MiddleCase("waiting-jewel-menu-77 button-0 then-yes",
                               ThenTheClick(waiting, Fixed(MenuButtonBox(0)), Party, Choice), yes, screen,
                               Reach{.open = Choice, .waiting = 0, .sent = {"c10641018456"}, .sound = true}));
    cases.push_back(MiddleCase("waiting-jewel-menu-77 cancel", waiting, MenuCancelBox(), screen,
                               Reach{.open = Party, .waiting = 0, .sent = {"c10331"}}));
}
} // namespace

std::vector<PressCase> MixCases(Core::PixelSize screen)
{
    std::vector<PressCase> cases;
    AddTheChaosModes(cases, screen);
    AddTheJewelMenu(cases, screen);
    AddTheJewelChoice(cases, screen);
    AddTheJewelResults(cases, screen);
    AddTheJewelUnmixes(cases, screen);
    AddTheWaitingMix(cases, screen);
    return cases;
}
} // namespace Client::Tests
