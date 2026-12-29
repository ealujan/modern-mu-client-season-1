#include "Gui/GuiModelBinding.h"

#include "Gui/GuiModel.h"
#include "Gui/GuiWords.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataTypes.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
#include <cstddef>
#include <format>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace Client::Gui
{
// A list inside each record of a list: its name and the array that reads it.
struct SublistDefinition
{
    std::string name;
    Rml::VariableDefinition* array = nullptr;
};

namespace
{
using RecordField = std::pair<std::string, GuiValue>;

// std::format's "{}": the shortest text that reads back as the same float, which season1's attributes read with
// std::from_chars. RmlUi's own text of a float has three decimals.
std::string ExactText(float value)
{
    return std::format("{}", value);
}

// A data expression's argument as the game's value. Its numbers are doubles: a whole one is an int.
GuiValue ValueOf(const Rml::Variant& argument)
{
    switch (argument.GetType())
    {
    case Rml::Variant::BOOL:
        return argument.Get<bool>();
    case Rml::Variant::BYTE:
    case Rml::Variant::CHAR:
    case Rml::Variant::INT:
    case Rml::Variant::INT64:
    case Rml::Variant::UINT:
    case Rml::Variant::UINT64:
        return argument.Get<int>();
    case Rml::Variant::FLOAT:
    case Rml::Variant::DOUBLE:
    {
        const auto number = argument.Get<double>();
        const bool fitsAnInt = number >= std::numeric_limits<int>::min() && number <= std::numeric_limits<int>::max();
        if (fitsAnInt && static_cast<double>(static_cast<int>(number)) == number)
        {
            return static_cast<int>(number);
        }
        return static_cast<float>(number);
    }
    default:
        return argument.Get<Rml::String>();
    }
}

// A record field's value, for reading only: a float as its exact text.
class ValueDefinition final : public Rml::VariableDefinition
{
public:
    ValueDefinition() : Rml::VariableDefinition(Rml::DataVariableType::Scalar) {}

    bool Get(void* pointer, Rml::Variant& variant) override
    {
        std::visit(
            [&variant](const auto& value)
            {
                if constexpr (std::is_same_v<std::decay_t<decltype(value)>, float>)
                {
                    variant = ExactText(value);
                }
                else
                {
                    variant = value;
                }
            },
            *static_cast<const GuiValue*>(pointer));
        return true;
    }

    bool Set(void* /*pointer*/, const Rml::Variant& /*variant*/) override
    {
        return false;
    }
};

// A record of a list: the item fields and the lists the list was bound with, and no other.
class RecordDefinition final : public Rml::VariableDefinition
{
public:
    RecordDefinition(std::vector<std::string> itemFields, std::vector<SublistDefinition> lists,
                     Rml::VariableDefinition& value)
        : Rml::VariableDefinition(Rml::DataVariableType::Struct), m_itemFields(std::move(itemFields)),
          m_lists(std::move(lists)), m_names(m_itemFields), m_value(value)
    {
        for (const SublistDefinition& list : m_lists)
        {
            m_names.push_back(list.name);
        }
        m_joinedNames = JoinedNames(m_names);
    }

    Rml::DataVariable Child(void* pointer, const Rml::DataAddressEntry& address) override
    {
        auto& record = *static_cast<GuiRecord*>(pointer);
        if (const auto list = std::ranges::find(m_lists, address.name, &SublistDefinition::name); list != m_lists.end())
        {
            const auto held = std::ranges::find(record.lists, address.name, &GuiSublist::name);
            return held == record.lists.end() ? Lacked(address.name) : Rml::DataVariable{list->array, &held->records};
        }
        if (std::ranges::find(m_itemFields, address.name) == m_itemFields.end())
        {
            Rml::Log::Message(Rml::Log::LT_WARNING, "A record has no field '%s': its fields are %s.",
                              address.name.c_str(), m_joinedNames.c_str());
            return {};
        }
        const auto field = std::ranges::find(record.fields, address.name, &RecordField::first);
        return field == record.fields.end() ? Lacked(address.name) : Rml::DataVariable{&m_value, &field->second};
    }

    Rml::StringList ReflectMemberNames() override
    {
        return m_names;
    }

private:
    static Rml::DataVariable Lacked(const Rml::String& name)
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "A record lacks its field '%s'.", name.c_str());
        return {};
    }

    std::vector<std::string> m_itemFields;
    std::vector<SublistDefinition> m_lists;
    // The fields and then the lists, and for the warnings: "a, b, c".
    std::vector<std::string> m_names;
    std::string m_joinedNames;
    Rml::VariableDefinition& m_value;
};
// `tr('Back to {0}', name)`: the word, then what goes in its marks, as a sum of texts would write it.
Rml::Variant Translated(const GuiWords& words, const Rml::VariantList& arguments)
{
    if (arguments.empty())
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "tr() has no word.");
        return {};
    }
    std::vector<std::string> texts;
    for (std::size_t at = 1; at < arguments.size(); ++at)
    {
        texts.push_back(arguments[at].Get<Rml::String>());
    }
    return Rml::Variant(words.Translate(arguments[0].Get<Rml::String>(), texts));
}
} // namespace

GuiModelBinding::GuiModelBinding() : m_value(std::make_unique<ValueDefinition>()) {}

GuiModelBinding::~GuiModelBinding() = default;

Rml::DataModelHandle GuiModelBinding::Bind(Rml::Context& context, GuiModel& model, const GuiWords& words)
{
    Rml::DataModelConstructor constructor = context.CreateDataModel(model.Name());
    if (!constructor)
    {
        return {};
    }
    constructor.RegisterArray<std::vector<std::string>>();
    constructor.RegisterTransformFunc("tr", [&words](const Rml::VariantList& arguments)
                                      { return Translated(words, arguments); });
    for (const GuiBinding& binding : model.Bindings())
    {
        BindField(constructor, binding);
    }
    for (const std::string& action : model.Actions())
    {
        constructor.BindEventCallback(
            action,
            [&model, action](Rml::DataModelHandle /*handle*/, Rml::Event& /*event*/, const Rml::VariantList& arguments)
            {
                GuiAction asked{.name = action, .arguments = {}};
                for (const Rml::Variant& argument : arguments)
                {
                    asked.arguments.push_back(ValueOf(argument));
                }
                model.Queue(std::move(asked));
            });
    }
    return constructor.GetModelHandle();
}

void GuiModelBinding::Refresh(const GuiModel& model, const std::string& field)
{
    const auto binding = std::ranges::find(model.Bindings(), field, &GuiBinding::field);
    if (binding == model.Bindings().end())
    {
        return;
    }
    if (const auto* const* list = std::get_if<std::vector<std::string>*>(&binding->pointer))
    {
        m_lists[field] = **list;
    }
    else if (const auto* records = std::get_if<GuiRecordList>(&binding->pointer))
    {
        m_records[field] = *records->records;
    }
}

// No setter: an assignment in the document (`data-value`, `data-checked` or `data-event-click="field = 1"`) changes
// nothing, and RmlUi logs a warning when it is tried.
void GuiModelBinding::BindField(Rml::DataModelConstructor& constructor, const GuiBinding& binding)
{
    std::visit(
        [&](const auto& pointer)
        {
            using Pointer = std::decay_t<decltype(pointer)>;
            if constexpr (std::is_same_v<Pointer, std::vector<std::string>*>)
            {
                constructor.Bind(binding.field, &(m_lists[binding.field] = *pointer));
            }
            else if constexpr (std::is_same_v<Pointer, GuiExactFloat>)
            {
                constructor.BindFunc(binding.field,
                                     [value = pointer.value](Rml::Variant& variant) { variant = ExactText(*value); });
            }
            else if constexpr (std::is_same_v<Pointer, GuiRecordList>)
            {
                BindRecords(constructor, binding.field, pointer);
            }
            else
            {
                constructor.BindFunc(binding.field, [pointer](Rml::Variant& variant) { variant = *pointer; });
            }
        },
        binding.pointer);
}

// RmlUi's own array of records, whose items `record` reads; `definitions` keeps both.
Rml::VariableDefinition* GuiModelBinding::ArrayOfRecords(std::vector<std::string> itemFields,
                                                         std::vector<SublistDefinition> lists)
{
    auto record = std::make_unique<RecordDefinition>(std::move(itemFields), std::move(lists), *m_value);
    auto array = std::make_unique<Rml::ArrayDefinition<std::vector<GuiRecord>>>(record.get());
    Rml::VariableDefinition* const made = array.get();
    m_definitions.push_back(std::move(record));
    m_definitions.push_back(std::move(array));
    return made;
}

// The array of the window's copy, with the arrays of the lists inside its records.
void GuiModelBinding::BindRecords(Rml::DataModelConstructor& constructor, const std::string& field,
                                  const GuiRecordList& list)
{
    std::vector<SublistDefinition> lists;
    for (const GuiItemList& sublist : list.itemLists)
    {
        lists.push_back({.name = sublist.name, .array = ArrayOfRecords(sublist.itemFields, {})});
    }
    std::vector<GuiRecord>& copy = m_records[field] = *list.records;
    constructor.BindCustomDataVariable(field,
                                       Rml::DataVariable(ArrayOfRecords(list.itemFields, std::move(lists)), &copy));
}
} // namespace Client::Gui
