#pragma once

#include "Gui/GuiModel.h"
#include "Gui/GuiWords.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataVariable.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

// How a window's data model reads its GuiModel (GuiHost::Open): every field for reading only, a float bound exact and
// a record's float as their shortest text that reads back the same, and each action queued on the model. The list and
// record fields are read from the window's own copies, taken again at each Changed. RmlUi keeps pointers to the copies
// and to the definitions it reads the records with: the binding stays where it was made and outlives the context.
namespace Client::Gui
{
struct SublistDefinition;

class GuiModelBinding
{
public:
    GuiModelBinding();
    GuiModelBinding(const GuiModelBinding&) = delete;
    GuiModelBinding& operator=(const GuiModelBinding&) = delete;
    GuiModelBinding(GuiModelBinding&&) = delete;
    GuiModelBinding& operator=(GuiModelBinding&&) = delete;
    ~GuiModelBinding();

    // `model` as `context`'s data model, or an empty handle if RmlUi does not make one. The context has one model: the
    // documents' `tr` is registered with it, over `words`, which outlive the context.
    [[nodiscard]] Rml::DataModelHandle Bind(Rml::Context& context, GuiModel& model, const GuiWords& words);
    // The window's copy of `field`, if it is a list or a record list, as the game's now.
    void Refresh(const GuiModel& model, const std::string& field);

private:
    void BindField(Rml::DataModelConstructor& constructor, const GuiBinding& binding);
    void BindRecords(Rml::DataModelConstructor& constructor, const std::string& field, const GuiRecordList& list);
    [[nodiscard]] Rml::VariableDefinition* ArrayOfRecords(std::vector<std::string> itemFields,
                                                          std::vector<SublistDefinition> lists);

    std::map<std::string, std::vector<std::string>> m_lists;
    std::map<std::string, std::vector<GuiRecord>> m_records;
    // A record field's value, shared by every record list.
    std::unique_ptr<Rml::VariableDefinition> m_value;
    // Each record list's record and array, and those of the lists inside its records.
    std::vector<std::unique_ptr<Rml::VariableDefinition>> m_definitions;
};
} // namespace Client::Gui
