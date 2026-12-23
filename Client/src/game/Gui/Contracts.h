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

// A model and the arguments of its actions, a line the file says about it after its fields (a field season1's document
// does not read, say; empty for none) and what its documents must know that no field says (`notes`, a paragraph).
struct ModelContract
{
    const Gui::GuiModel& model;
    std::span<const ActionContract> actions;
    std::string_view note{};
    std::string_view notes{};
};

// For each model in turn, its name, each field with its kind in the order they were bound (a record list with its
// items' fields) and its note, each of its actions with its arguments, the zones its documents may name and its notes,
// each list only if it has any.
[[nodiscard]] GAME_API std::string ContractsText(std::span<const ModelContract> models);
} // namespace Client::GameGui
