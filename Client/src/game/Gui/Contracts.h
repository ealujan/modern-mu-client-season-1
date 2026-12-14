#pragma once

#include "GameApi.h"

#include <span>
#include <string>
#include <string_view>

namespace Client::Gui
{
class GuiModel;
} // namespace Client::Gui

// Client/assets/Interface/contracts.md: what a skin's documents may bind, written from the models themselves so it
// never falls behind them. test_options_panel compares the file with ContractsText byte for byte.
namespace Client::GameGui
{
// An action as a document calls it: `set(field, value)` has the arguments "field, value".
struct ActionContract
{
    std::string_view name;
    std::string_view arguments;
};

// The model's name, each field with its kind in the order they were bound, and each of the model's actions with its
// arguments from `actions`.
[[nodiscard]] GAME_API std::string ContractsText(const Gui::GuiModel& model, std::span<const ActionContract> actions);
} // namespace Client::GameGui
