#pragma once

#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "support/DialogPresses.h"

#include <cstddef>
#include <initializer_list>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// The groups' scripts and the builders they share (dialogs Task 2).
namespace Client::Tests
{
[[nodiscard]] std::vector<PressCase> MenuAndNoticeCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> BoxCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> QuestionCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> MixCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> PanelAndMoveCases(Core::PixelSize screen);

// The pieces of the first group, in their own files.
[[nodiscard]] std::vector<PressCase> MenuCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> OkCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> RequestCases(Core::PixelSize screen);
[[nodiscard]] std::vector<PressCase> NumberAndMoneyCases(Core::PixelSize screen);

// The bytes of a packet written as numbers.
[[nodiscard]] std::vector<std::byte> BytesOf(std::initializer_list<int> values);
// A name of `size` bytes padded with zeros.
[[nodiscard]] std::vector<std::byte> NameOfSize(std::string_view name, std::size_t size);
// The opener that makes `state`'s dialog, then plays `more` on the scene (typing a text, a packet).
[[nodiscard]] Opener OpenStateThen(std::string state, PressOf more);

// The opener of one of Task 1's states by its name.
[[nodiscard]] Opener OpenState(std::string name);

// The pixel at the middle of a box on a screen.
[[nodiscard]] MousePixel MiddleOf(const Box& box, Core::PixelSize screen);

// `first`, then the packet of `request`, taken in a frame of its own; 0x7d3a10c and 0x7d3a110 are then `open` and
// `waiting`.
[[nodiscard]] Opener ThenTheRequest(Opener first, Opener request, std::int32_t open, std::int32_t waiting);
// `first`, then a click at the middle of the box, which leaves `open` and `waiting`.
[[nodiscard]] Opener ThenTheClick(Opener first, BoxOfTheScene box, std::int32_t open, std::int32_t waiting);
// The box, wherever the scene is.
[[nodiscard]] BoxOfTheScene Fixed(const Box& box);

// The server's requests, by their packets: a party's (0x77) and a trade's (0x78).
[[nodiscard]] Opener OpenTheParty();
[[nodiscard]] Opener OpenTheTrade();

// A press of the left button at a pixel, a key (the mouse stays at a corner) and a typed text.
[[nodiscard]] PressOf ClickAt(MousePixel pixel);
[[nodiscard]] PressOf KeyPress(Input::Key key);
[[nodiscard]] PressOf TypeText(std::string text);
[[nodiscard]] PressOf HeldAt(MousePixel pixel, std::int32_t frames);
[[nodiscard]] PressOf HoverAt(MousePixel pixel);
[[nodiscard]] PressOf DoubleClickAt(MousePixel pixel);
[[nodiscard]] PressOf WheelAt(MousePixel pixel, float notches);

// One case with a name, an opener, a press and what it reaches.
[[nodiscard]] PressCase CaseOf(std::string name, Opener open, PressOf press, Reach reach);

// The eight edge presses of a box as cases: each inside one reaches `inside`, each outside one reaches nothing. With
// `lit`, the inside presses also draw something different from their outside pair.
[[nodiscard]] std::vector<PressCase> EdgeCases(const std::string& base, const Opener& open, const Box& box,
                                               Core::PixelSize screen, const Reach& inside, bool lit);

// The same eight presses of a box read from the scene after the opener (a button where the opener put it).
[[nodiscard]] std::vector<PressCase> LateEdgeCases(const std::string& base, const Opener& open,
                                                   const BoxOfTheScene& aim, const Reach& inside, bool lit);
[[nodiscard]] PressCase LateMiddleCase(const std::string& name, const Opener& open, const BoxOfTheScene& aim,
                                       const Reach& reach);

// The click at the middle of the box, as an inside press.
[[nodiscard]] PressCase MiddleCase(const std::string& name, const Opener& open, const Box& box, Core::PixelSize screen,
                                   const Reach& reach);

// Sets what the last frame of every outside press of `cases` must show (a page, a field).
void OutsideShows(std::vector<PressCase>& cases, const std::string& line);

// What the outside presses of `cases` reach, when the dialog does not leave them as "nothing" (the sound).
void OutsideReaches(std::vector<PressCase>& cases, const Reach& reach);

// The cases of `cases` as moves of the mouse only (the edges of what a draw lights).
void AsHovers(std::vector<PressCase>& cases);

// Sets the reach of the cases of `cases` whose name ends with `suffix`.
void ReachOf(std::vector<PressCase>& cases, std::string_view suffix, const Reach& reach);

// Removes the cases of `cases` whose name ends with one of `suffixes` (an edge whose other side is another button).
void WithoutEdges(std::vector<PressCase>& cases, std::initializer_list<std::string_view> suffixes);

// Appends `more` to `cases`.
void Append(std::vector<PressCase>& cases, std::vector<PressCase> more);

// What Enter reaches on a dialog that has no use for it: the dialog stays, nothing is sent and the chat takes the
// focus.
[[nodiscard]] Reach EnterGoesToTheChat();

// What a closing press reaches: the dialog closed, with or without the button's sound.
[[nodiscard]] Reach Closes(bool sound);
// What a closing press reaches when the sound is not asserted (a world sound can be the last one asked in the frame).
[[nodiscard]] Reach Closed();
} // namespace Client::Tests
