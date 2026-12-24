#pragma once

#include "Kernel/WindowLayouts.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Ui/KitColors.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// The commands window as plain data (interface step 6, social Task 2): what the HUD's stage 18 reads of the game, in
// its order and with its rand(), for the commands' document to show. Texts in UTF-8, as the game composes them; the
// names' and the card's colours are kinds.
namespace Client::Hud
{
// 0x6c8e5c and 0x6c8e64 of the commands' texts: the fills leave them in the DC, and the document draws each text in the
// colors its RML names (the same ones).
namespace CommandsText
{
// 0x40a6b5 and 0x40a89f.
inline constexpr Render::Text::TextColors Title{.text = Render::PackedColor{0xffffffffu},
                                                .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::Text::TextColors Names{.text = Render::PackedColor{0xffffffffu},
                                                .background = Render::PackedColor{0x00141414u}};
// 0x40ab2e: the chosen player's name in the title box, then the same name next to the mouse.
inline constexpr Render::Text::TextColors ChosenName{.text = Ui::KitColors::PaleGold,
                                                     .background = Render::PackedColor{0x00141414u}};
inline constexpr Render::Text::TextColors NextToTheMouse{.text = Render::PackedColor{0xffffffffu},
                                                         .background = Render::PackedColor{0x00141414u}};
} // namespace CommandsText

struct CommandsButton
{
    // The chosen one's button is gray.
    bool chosen = false;
};

struct CommandsName
{
    // Text.bmd's name of the command.
    std::string text;
    // "normal", "elegido" (the chosen command) or "encima" (the mouse over its button, from the layout).
    std::string kind = "normal";
    // With the click pending: the chosen or hovered name is gray, not gold.
    bool pressed = false;
    bool checked = false;
};

struct CommandsHelp
{
    bool shown = false;
    std::string text;
};

// 0x40aa80: the chosen player's card at the mouse.
struct CommandsCard
{
    bool shown = false;
    // The mouse + 5, as the original's floats.
    float left = 0.0f;
    float top = 0.0f;
    std::string name;
    // "listo" (the chosen command is for them and ready) or "no-listo".
    std::string kind = "no-listo";
};

struct CommandsView
{
    std::string title;
    // By command; 0 is not a button.
    std::array<CommandsButton, Kernel::CommandButtonCount> buttons{};
    std::array<CommandsName, Kernel::CommandButtonCount> names{};
    CommandsHelp closeHelp;
    // The chosen player's name in the title box at (x + 0x23, y + 0x2d).
    std::string chosenName;
    CommandsCard card;
    // The chosen command's notice, in black.
    bool noticeShown = false;
    std::string notice;
};

struct CommandsPlace
{
    std::int32_t x = 0;
    std::int32_t y = 0;
    Kernel::CommandsLayout layout;
};

// What the HUD asks of the commands' document. Without it (nullptr in ModuleStates, or no place), the corner is
// today's (0x1c2, 0) and the layout the default.
struct CommandsPorts
{
    // The window laid out with `view` (its title and buttons; the names, the card and the notice come once it has its
    // place, as the names' hover depends on where it stands): its corner and its places.
    std::function<std::optional<CommandsPlace>(const CommandsView& view)> place;
    std::function<void(const CommandsView& view)> show;
};
} // namespace Client::Hud
