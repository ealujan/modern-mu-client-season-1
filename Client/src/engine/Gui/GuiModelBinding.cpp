#include "Gui/GuiModelBinding.h"

#include "Gui/GuiModel.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataTypes.h>
#include <RmlUi/Core/DataVariable.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Variant.h>

#include <algorithm>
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

std::string NamesOf(const std::vector<std::string>& names)
{
    std::string joined;
    for (const std::string& name : names)
    {
        joined += joined.empty() ? name : ", " + name;
    }
    return joined;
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

// A record of a list: the item fields the list was bound with, and no other.
class RecordDefinition final : public Rml::VariableDefinition
{
public:
    RecordDefinition(std::vector<std::string> itemFields, Rml::VariableDefinition& value)
        : Rml::VariableDefinition(Rml::DataVariableType::Struct), m_itemFields(std::move(itemFields)),
          m_fieldNames(NamesOf(m_itemFields)), m_value(value)
    {
    }

    Rml::DataVariable Child(void* pointer, const Rml::DataAddressEntry& address) override
    {
        if (std::ranges::find(m_itemFields, address.name) == m_itemFields.end())
        {
            Rml::Log::Message(Rml::Log::LT_WARNING, "A record has no field '%s': its fields are %s.",
                              address.name.c_str(), m_fieldNames.c_str());
            return {};
        }
        std::vector<RecordField>& fields = static_cast<GuiRecord*>(pointer)->fields;
        const auto field = std::ranges::find(fields, address.name, &RecordField::first);
        if (field == fields.end())
        {
            Rml::Log::Message(Rml::Log::LT_WARNING, "A record lacks its field '%s'.", address.name.c_str());
            return {};
        }
        return {&m_value, &field->second};
    }

    Rml::StringList ReflectMemberNames() override
    {
        return m_itemFields;
    }

private:
    std::vector<std::string> m_itemFields;
    // For the warnings: "a, b, c".
    std::string m_fieldNames;
    Rml::VariableDefinition& m_value;
};
} // namespace

GuiModelBinding::GuiModelBinding() : m_value(std::make_unique<ValueDefinition>()) {}

GuiModelBinding::~GuiModelBinding() = default;

Rml::DataModelHandle GuiModelBinding::Bind(Rml::Context& context, GuiModel& model)
{
    Rml::DataModelConstructor constructor = context.CreateDataModel(model.Name());
    if (!constructor)
    {
        return {};
    }
    constructor.RegisterArray<std::vector<std::string>>();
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

// RmlUi's own array of the window's copy, whose items are records.
void GuiModelBinding::BindRecords(Rml::DataModelConstructor& constructor, const std::string& field,
                                  const GuiRecordList& list)
{
    auto record = std::make_unique<RecordDefinition>(list.itemFields, *m_value);
    auto array = std::make_unique<Rml::ArrayDefinition<std::vector<GuiRecord>>>(record.get());
    std::vector<GuiRecord>& copy = m_records[field] = *list.records;
    constructor.BindCustomDataVariable(field, Rml::DataVariable(array.get(), &copy));
    m_definitions.push_back(std::move(record));
    m_definitions.push_back(std::move(array));
}
} // namespace Client::Gui
