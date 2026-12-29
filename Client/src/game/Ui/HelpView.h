#pragma once

#include <string>

// A help a window's mouse test found, as a view (interface step 6): the character, the pet and the quest windows fill
// one each frame, and their documents show it where the game's help box goes.
namespace Client::Ui
{
struct HelpView
{
    bool shown = false;
    // UTF-8, read from the game's bytes (Core::ReadMixed).
    std::string text;

    friend bool operator==(const HelpView&, const HelpView&) = default;
};
} // namespace Client::Ui
