#include "support/GuiScenes.h"
#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "support/DialogPressScripts.h"
#include "support/DialogPresses.h"
#include "Kernel/WorldState.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <format>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iterator>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
// The corner the mouse waits at while a key is pressed: over no dialog.
constexpr MousePixel QuietCorner{4, 4};

std::string SideOf(const std::string& note)
{
    return note.substr(0, note.find('-'));
}
} // namespace

Opener OpenState(std::string name)
{
    return [name = std::move(name)](DialogPressScene& scene) { scene.OpenTheState(name); };
}

namespace
{
void ExpectTheDialogs(DialogPressScene& scene, std::int32_t open, std::int32_t waiting)
{
    EXPECT_EQ(scene.World().Dialogs().current, open);
    EXPECT_EQ(scene.World().Dialogs().pending, waiting);
}
} // namespace

Opener ThenTheRequest(Opener first, Opener request, std::int32_t open, std::int32_t waiting)
{
    return [first = std::move(first), request = std::move(request), open, waiting](DialogPressScene& scene)
    {
        first(scene);
        request(scene);
        static_cast<void>(scene.Frame("request"));
        ExpectTheDialogs(scene, open, waiting);
    };
}

Opener ThenTheClick(Opener first, BoxOfTheScene box, std::int32_t open, std::int32_t waiting)
{
    return [first = std::move(first), box = std::move(box), open, waiting](DialogPressScene& scene)
    {
        first(scene);
        static_cast<void>(scene.PlayThePress(ClickAt(MiddlePixelOf(box(scene), scene.Screen())), "first"));
        ExpectTheDialogs(scene, open, waiting);
    };
}

BoxOfTheScene Fixed(const Box& box)
{
    return [box](DialogPressScene&) { return box; };
}

std::vector<std::byte> BytesOf(std::initializer_list<int> values)
{
    std::vector<std::byte> bytes;
    for (const int value : values)
        bytes.push_back(static_cast<std::byte>(value));
    return bytes;
}

std::vector<std::byte> NameOfSize(std::string_view name, std::size_t size)
{
    std::vector<std::byte> bytes(size, std::byte{0});
    for (std::size_t at = 0; at < name.size() && at < size; ++at)
        bytes[at] = static_cast<std::byte>(static_cast<unsigned char>(name[at]));
    return bytes;
}

Opener OpenStateThen(std::string state, PressOf more)
{
    return [state = std::move(state), more = std::move(more)](DialogPressScene& scene)
    {
        scene.OpenTheState(state);
        static_cast<void>(scene.PlayThePress(more, "typed"));
    };
}

MousePixel MiddleOf(const Box& box, Core::PixelSize screen)
{
    return MiddlePixelOf(box, screen);
}

PressOf ClickAt(MousePixel pixel)
{
    return PressOf{.gesture = Gesture::Left, .pixel = pixel};
}

PressOf KeyPress(Input::Key key)
{
    return PressOf{.gesture = Gesture::Key, .pixel = QuietCorner, .key = key};
}

PressOf TypeText(std::string text)
{
    return PressOf{.gesture = Gesture::Text, .pixel = QuietCorner, .text = std::move(text)};
}

PressOf HeldAt(MousePixel pixel, std::int32_t frames)
{
    return PressOf{.gesture = Gesture::Held, .pixel = pixel, .frames = frames};
}

PressOf HoverAt(MousePixel pixel)
{
    return PressOf{.gesture = Gesture::Hover, .pixel = pixel};
}

PressOf DoubleClickAt(MousePixel pixel)
{
    return PressOf{.gesture = Gesture::Left, .pixel = pixel, .doubleClick = true};
}

PressOf WheelAt(MousePixel pixel, float notches)
{
    return PressOf{.gesture = Gesture::Wheel, .pixel = pixel, .notches = notches};
}

PressCase CaseOf(std::string name, Opener open, PressOf press, Reach reach)
{
    return PressCase{
        .name = std::move(name), .open = std::move(open), .press = std::move(press), .reach = std::move(reach)};
}

std::vector<PressCase> EdgeCases(const std::string& base, const Opener& open, const Box& box, Core::PixelSize screen,
                                 const Reach& inside, bool lit)
{
    std::vector<PressCase> cases;
    for (const EdgePress& edge : EdgePressesOf(box, screen))
    {
        PressCase edgeCase = CaseOf(base + " " + edge.note, open, ClickAt(edge.pixel), Reach{.nothing = true});
        if (edge.inside)
        {
            edgeCase.reach = inside;
            edgeCase.reach.lights = lit;
        }
        edgeCase.pair = base + " " + SideOf(edge.note);
        cases.push_back(std::move(edgeCase));
    }
    return cases;
}

std::vector<PressCase> LateEdgeCases(const std::string& base, const Opener& open, const BoxOfTheScene& aim,
                                     const Reach& inside, bool lit)
{
    constexpr std::array<std::string_view, 8> Sides{"left-in", "left-out", "right-in",  "right-out",
                                                    "top-in",  "top-out",  "bottom-in", "bottom-out"};
    std::vector<PressCase> cases;
    for (const std::string_view side : Sides)
    {
        const bool in = side.ends_with("-in");
        PressCase edgeCase =
            CaseOf(std::format("{} {}", base, side), open, PressOf{}, in ? inside : Reach{.nothing = true});
        edgeCase.reach.lights = in && lit;
        edgeCase.aim = aim;
        edgeCase.side = std::string(side);
        edgeCase.pair = std::format("{} {}", base, side.substr(0, side.find('-')));
        cases.push_back(std::move(edgeCase));
    }
    return cases;
}

PressCase LateMiddleCase(const std::string& name, const Opener& open, const BoxOfTheScene& aim, const Reach& reach)
{
    PressCase pressCase = CaseOf(name, open, PressOf{}, reach);
    pressCase.aim = aim;
    pressCase.side = "middle";
    return pressCase;
}

PressCase MiddleCase(const std::string& name, const Opener& open, const Box& box, Core::PixelSize screen,
                     const Reach& reach)
{
    return CaseOf(name, open, ClickAt(MiddleOf(box, screen)), reach);
}

void OutsideShows(std::vector<PressCase>& cases, const std::string& line)
{
    for (PressCase& pressCase : cases)
    {
        if (pressCase.reach.nothing)
            pressCase.reach.line = line;
    }
}

void OutsideReaches(std::vector<PressCase>& cases, const Reach& reach)
{
    for (PressCase& pressCase : cases)
    {
        if (pressCase.reach.nothing)
            pressCase.reach = reach;
    }
}

void AsHovers(std::vector<PressCase>& cases)
{
    for (PressCase& pressCase : cases)
        pressCase.press.gesture = Gesture::Hover;
}

void ReachOf(std::vector<PressCase>& cases, std::string_view suffix, const Reach& reach)
{
    for (PressCase& pressCase : cases)
    {
        if (pressCase.name.ends_with(suffix))
        {
            const bool lights = pressCase.reach.lights;
            pressCase.reach = reach;
            pressCase.reach.lights = lights;
        }
    }
}

void WithoutEdges(std::vector<PressCase>& cases, std::initializer_list<std::string_view> suffixes)
{
    std::erase_if(cases,
                  [&suffixes](const PressCase& pressCase)
                  {
                      return std::ranges::any_of(suffixes, [&pressCase](std::string_view suffix)
                                                 { return pressCase.name.ends_with(suffix); });
                  });
}

void Append(std::vector<PressCase>& cases, std::vector<PressCase> more)
{
    cases.insert(cases.end(), std::make_move_iterator(more.begin()), std::make_move_iterator(more.end()));
}

Reach EnterGoesToTheChat()
{
    return Reach{.stays = true, .noPacket = true, .sound = false, .line = " focus=1 "};
}

Reach Closed()
{
    return Reach{.open = 0, .waiting = 0};
}

Reach Closes(bool sound)
{
    return Reach{.open = 0, .waiting = 0, .sound = sound};
}
} // namespace Client::Tests
