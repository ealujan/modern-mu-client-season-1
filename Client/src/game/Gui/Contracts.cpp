#include "Gui/Contracts.h"

#include "Gui/GuiModel.h"

#include <algorithm>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view Introduction =
    "# Skin contracts\n"
    "\n"
    "What each window's model gives a skin's documents: a document binds the model by its name (`data-model`), shows\n"
    "its fields and calls its actions. Generated from the models by `GameGui::ContractsText`; `test_options_panel`\n"
    "fails when this file differs from what it generates.\n";

struct KindName
{
    std::string operator()(const bool*) const
    {
        return "bool";
    }
    std::string operator()(const int*) const
    {
        return "int";
    }
    std::string operator()(const float*) const
    {
        return "float";
    }
    std::string operator()(const std::string*) const
    {
        return "string";
    }
    std::string operator()(const std::vector<std::string>*) const
    {
        return "list of strings";
    }
    std::string operator()(const Gui::GuiExactFloat&) const
    {
        return "exact float";
    }
    std::string operator()(const Gui::GuiRecordList& list) const
    {
        std::vector<std::string> names = list.itemFields;
        for (const Gui::GuiItemList& sublist : list.itemLists)
        {
            names.push_back(
                std::format("{}: list of records ({})", sublist.name, Gui::JoinedNames(sublist.itemFields)));
        }
        return std::format("list of records ({})", Gui::JoinedNames(names));
    }
};

std::string_view ArgumentsOf(std::string_view action, std::span<const ActionContract> actions)
{
    const auto found = std::ranges::find(actions, action, &ActionContract::name);
    return found != actions.end() ? found->arguments : std::string_view{};
}

void AddModel(std::string& text, const ModelContract& contract)
{
    text += std::format("\n## {}\n\n| Field | Kind |\n| --- | --- |\n", contract.model.Name());
    for (const Gui::GuiBinding& binding : contract.model.Bindings())
    {
        text += std::format("| `{}` | {} |\n", binding.field, std::visit(KindName{}, binding.pointer));
    }
    if (!contract.note.empty())
    {
        text += std::format("\n{}\n", contract.note);
    }
    const std::vector<std::string> actions = contract.model.Actions();
    if (!actions.empty())
    {
        text += "\nActions:\n\n";
    }
    for (const std::string& action : actions)
    {
        text += std::format("- `{}({})`\n", action, ArgumentsOf(action, contract.actions));
    }
    const std::vector<std::string> zones = contract.model.Zones();
    if (!zones.empty())
    {
        text += "\nZones:\n\n";
        for (const std::string& zone : zones)
        {
            text += std::format("- `{}`\n", zone);
        }
    }
    if (!contract.notes.empty())
    {
        text += std::format("\nNotes:\n\n{}\n", contract.notes);
    }
}
} // namespace

std::string ContractsText(std::span<const ModelContract> models)
{
    std::string text{Introduction};
    for (const ModelContract& contract : models)
    {
        AddModel(text, contract);
    }
    return text;
}
} // namespace Client::GameGui
