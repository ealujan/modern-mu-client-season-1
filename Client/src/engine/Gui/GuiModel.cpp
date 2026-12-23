#include "Gui/GuiModel.h"

#include <algorithm>
#include <cassert>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
std::string JoinedNames(const std::vector<std::string>& names)
{
    std::string joined;
    for (const std::string& name : names)
    {
        joined += joined.empty() ? name : ", " + name;
    }
    return joined;
}

GuiModel::GuiModel(std::string name) : m_name(std::move(name)) {}

void GuiModel::Bind(std::string field, bool* value)
{
    Add(std::move(field), value);
}

void GuiModel::Bind(std::string field, int* value)
{
    Add(std::move(field), value);
}

void GuiModel::Bind(std::string field, float* value)
{
    Add(std::move(field), value);
}

void GuiModel::Bind(std::string field, std::string* value)
{
    Add(std::move(field), value);
}

void GuiModel::Bind(std::string field, std::vector<std::string>* value)
{
    Add(std::move(field), value);
}

void GuiModel::BindExact(std::string field, float* value)
{
    Add(std::move(field), GuiExactFloat{.value = value});
}

void GuiModel::Bind(std::string field, std::vector<GuiRecord>* value, std::vector<std::string> itemFields,
                    std::vector<GuiItemList> itemLists)
{
    assert(value != nullptr && "a record list is bound to a list that exists");
    Add(std::move(field),
        GuiRecordList{.records = value, .itemFields = std::move(itemFields), .itemLists = std::move(itemLists)});
}

void GuiModel::Action(std::string name)
{
    m_actions.push_back(std::move(name));
}

void GuiModel::Zone(std::string name)
{
    m_zones.push_back(std::move(name));
}

void GuiModel::Changed(std::string_view field)
{
    const bool bound = std::ranges::find(m_bindings, field, &GuiBinding::field) != m_bindings.end();
    assert(bound && "Changed names a field that was never bound");
    if (bound && std::ranges::find(m_changed, field) == m_changed.end())
    {
        m_changed.emplace_back(field);
    }
}

std::vector<GuiAction> GuiModel::TakeActions()
{
    return std::exchange(m_queued, {});
}

std::vector<std::string> GuiModel::Fields() const
{
    std::vector<std::string> fields;
    fields.reserve(m_bindings.size());
    for (const GuiBinding& binding : m_bindings)
    {
        fields.push_back(binding.field);
    }
    return fields;
}

std::vector<std::string> GuiModel::Actions() const
{
    return m_actions;
}

std::vector<std::string> GuiModel::Zones() const
{
    return m_zones;
}

const std::string& GuiModel::Name() const
{
    return m_name;
}

const std::vector<GuiBinding>& GuiModel::Bindings() const
{
    return m_bindings;
}

void GuiModel::Queue(GuiAction action)
{
    m_queued.push_back(std::move(action));
}

std::vector<std::string> GuiModel::TakeChanged()
{
    return std::exchange(m_changed, {});
}

void GuiModel::Add(std::string field, GuiFieldPointer pointer)
{
    const bool taken = std::ranges::find(m_bindings, field, &GuiBinding::field) != m_bindings.end();
    assert(!taken && "a field is bound once");
    if (taken)
    {
        return;
    }
    m_bindings.push_back(GuiBinding{.field = std::move(field), .pointer = std::move(pointer)});
}
} // namespace Client::Gui
