#pragma once

#include "Kernel/WindowLayouts.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The pet window and the raven's label as plain data (interface step 6): what their turn reads of the game, with its
// rand() and writes, for their documents to show. Texts in UTF-8, as the game composes them; a colour is a kind.
namespace Client::Pets
{
// mascota.rml on the Right canvas, mascota-cuervo.rml on the RightTop one.
enum class PetLayer : std::uint8_t
{
    Window,
    Raven,
};

// What the window's tab shows: none with the window closed.
enum class PetContent : std::uint8_t
{
    None,
    Horse,
    NoHorse,
    Raven,
    NoRaven,
};

struct PetLine
{
    std::string text;
    std::int32_t top = 0;
    // falta: the leadership falls short.
    bool lacking = false;
};

struct PetView
{
    bool characterOpen = false;
    // 0x723911 at 2.
    bool windowOpen = false;
    Ui::HelpView buttonHelp;
    std::uint8_t tab = 0;
    std::string title;
    std::string horseName;
    Ui::HelpView closeHelp;
    PetContent content{};
    // The tab's pet name, or the missing text.
    std::string name;
    std::string missing;
    std::string level;
    // The column as 0x4149b0 steps it. Its tops, and durabilityTop, are from the window's corner.
    std::vector<PetLine> lines;
    // Exact.
    float durabilityTop = 0.0f;
    float durabilityWidth = 0.0f;
    bool commandsShown = false;
    std::string commandsTitle;
    std::array<std::string, 4> commands{};
    // The first command under the mouse.
    std::int32_t commandHelp = -1;
    std::string commandHelpText;
    // The raven's label (0x418460), drawn with or without the window.
    bool ravenShown = false;
    std::string ravenName;
    std::int32_t ravenNameEnd = 0;
    // Exact.
    float ravenLeft = 0.0f;
    float orderLeft = 0.0f;
    float orderU = 0.0f;
    float orderV = 0.0f;
    std::int32_t gaugeFill = 0;
    Ui::HelpView orderHelp;
};

// What the HUD asks of the pet's documents.
struct PetPorts
{
    // The layer's documents shown and drawn with `view`; the window's layout from its zones, none without them (and
    // always none for Raven).
    std::function<std::optional<Kernel::PetLayout>(PetLayer layer, const PetView& view)> show;
};
} // namespace Client::Pets
