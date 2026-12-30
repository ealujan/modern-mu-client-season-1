#pragma once

#include "Core/Expected.h"
#include "Hud/ModuleStates.h"
#include "Ui/DialogView.h"
#include "Ui/OldControls.h"
#include "Ui/Widget.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace Client::Tables
{
class TextTable;
}

namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

// What the files of the dialogs' fill share: GameDialogFill (the menu and the notices), GameDialogBoxFill (the message
// boxes), GameDialogQuestionFill (the questions) and GameDialogMixFill (the chaos box mode and the jewel mix).
namespace Client::Hud::Dialogs
{
struct Fill
{
    Ui::GameHudContext& context;
    const ModuleStates& states;
    Ui::DialogView& view;
};

[[nodiscard]] Core::Expected<std::string_view, std::string> TextOf(const Fill& fill, std::size_t index);

// Where the open dialog's document put a place the mouse lights, or the original's box of its mouse test.
[[nodiscard]] Ui::Rect ArtZoneOf(const Fill& fill, std::string_view zone, int index, const Ui::Rect& original);

// The buttons' mouse test: [x, x + width] × [y, y + height], the edges included.
[[nodiscard]] bool MouseInClosed(const Fill& fill, const Ui::Rect& box);

// A sprintf into a stack buffer of 0x62db60: what does not fit overwrites the stack, so it stops.
[[nodiscard]] Core::Expected<std::string, std::string> Fits(const Tables::TextTable* texts, std::string text,
                                                            std::size_t room, std::string_view where);

// 0x8a, 0x8b, 0x8c, 0x8d, 0x97 and 0x9b.
[[nodiscard]] bool IsABoxDialog(std::int32_t id);
[[nodiscard]] Core::Expected<void, std::string> FillTheBoxDialog(Fill& fill, std::int32_t id);

// The yes/no dialogs, the personal shop's box (0x91) and the confirm box (0x9c).
[[nodiscard]] bool IsAQuestionDialog(std::int32_t id);
[[nodiscard]] Core::Expected<void, std::string> FillTheQuestionDialog(Fill& fill, std::int32_t id);

// The chaos box mode (0x8e) and the jewel mix (0xa1, 0xa2, 0xa4, 0xa5 and 0xa6).
[[nodiscard]] bool IsAMixDialog(std::int32_t id);
[[nodiscard]] Core::Expected<void, std::string> FillTheMixDialog(Fill& fill, std::int32_t id);

// 0x468320's writes and what it draws of `edit`, left in the view: nothing of a hidden one.
void FillTheField(Fill& fill, Ui::OldEdit& edit, bool focused);

// The rows of the box from DialogTextTop, and 0x8d's answers below them.
[[nodiscard]] Core::Expected<void, std::string> FillTheBoxText(Fill& fill, std::int32_t id);
} // namespace Client::Hud::Dialogs
