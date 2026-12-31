#pragma once

#include "GameApi.h"
#include "Gui/GuiModel.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// How a family's view reaches its documents (interface step 4's bar, and the families after it). A family writes one
//     template <typename Visit> void Each<Layer>Field(Shown& shown, const View& view, Visit& visit)
// for each of its layers, calling `visit(name, shown.field, view.field)` for each field, and gets from it
// - its binding: a FieldBinder visits the shown view's fields and binds each to the variable the documents read (a
//   float through GuiModel::BindExact, as the original's exact places need);
// - its Changed marks: a FieldFiller copies each field from a view and marks the ones that differ.
// A member that is a struct is visited member by member, its names joined in camel case (life.help.shown is
// lifeHelpShown); a std::array is visited as <name><index> (ArrayFieldNames and EachArrayField); a list of records is a
// FieldList, and `each` visits one item's fields (`each(shownItem, viewItem, visit)`, the item's names as the document
// reads them, `item.<name>`).
namespace Client::GameGui
{
// The word a document reads in `font` for a font: normal, bold, bigbold, other12 or credits.
[[nodiscard]] GAME_API std::string_view FontNameOf(Render::Text::FontKind font);

// A packed color's eight hex digits, the dword (0xAABBGGRR) the documents' `colors` and `text-color` read.
[[nodiscard]] inline std::string HexOf(Render::PackedColor color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

// The same value: a float by its bits, so a NaN that stays is no change.
template <typename T> [[nodiscard]] bool SameValue(const T& a, const T& b)
{
    if constexpr (std::is_same_v<T, float>)
        return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
    else
        return a == b;
}

// A list of records: what the documents show, the records they read, and how to visit an item's fields.
template <typename Item, typename EachItemField> struct FieldList
{
    std::vector<Item>& shown;
    std::vector<Gui::GuiRecord>& records;
    EachItemField each;
};

// A record list of `shown`, in `records`.
template <typename Item, typename Each>
FieldList<Item, Each> ListOf(std::vector<Item>& shown, std::vector<Gui::GuiRecord>& records)
{
    return FieldList<Item, Each>{.shown = shown, .records = records, .each = {}};
}

// `items` as the records a document reads: each item's fields under their names.
template <typename Item, typename EachItemField>
[[nodiscard]] std::vector<Gui::GuiRecord> RecordsOf(const std::vector<Item>& items, EachItemField each)
{
    std::vector<Gui::GuiRecord> records;
    records.reserve(items.size());
    for (const Item& item : items)
    {
        Gui::GuiRecord record;
        auto add = [&record](std::string_view name, const auto& value, const auto& /*same*/)
        { record.fields.emplace_back(std::string(name), Gui::GuiValue(value)); };
        each(item, item, add);
        records.push_back(std::move(record));
    }
    return records;
}

// The names `each` visits for one item.
template <typename Item, typename EachItemField>
[[nodiscard]] std::vector<std::string> ItemFieldNames(EachItemField each)
{
    std::vector<std::string> names;
    auto add = [&names](std::string_view name, const auto& /*shown*/, const auto& /*view*/)
    { names.emplace_back(name); };
    const Item item;
    each(item, item, add);
    return names;
}

// The names of an array's elements, <name><index>: built once by the family, so a fill does not build them again.
template <std::size_t Count> [[nodiscard]] std::array<std::string, Count> ArrayFieldNames(std::string_view name)
{
    std::array<std::string, Count> names;
    for (std::size_t index = 0; index < Count; ++index)
        names[index] = std::string(name) + std::to_string(index);
    return names;
}

// An array's elements, each under its name from ArrayFieldNames.
template <typename T, std::size_t Count, typename Visit>
void EachArrayField(const std::array<std::string, Count>& names, std::array<T, Count>& shown,
                    const std::array<T, Count>& view, Visit& visit)
{
    for (std::size_t index = 0; index < Count; ++index)
        visit(names[index], shown[index], view[index]);
}

// Binds each field it visits to the variable the documents show.
class FieldBinder
{
public:
    explicit FieldBinder(Gui::GuiModel& model) : m_model(model) {}

    template <typename T> void operator()(std::string_view name, T& shown, const T& /*view*/)
    {
        if constexpr (std::is_same_v<T, float>)
            m_model.BindExact(std::string(name), &shown);
        else
            m_model.Bind(std::string(name), &shown);
    }

    template <typename Item, typename EachItemField>
    void operator()(std::string_view name, const FieldList<Item, EachItemField>& list,
                    const std::vector<Item>& /*view*/)
    {
        m_model.Bind(std::string(name), &list.records, ItemFieldNames<Item>(list.each));
    }

private:
    Gui::GuiModel& m_model;
};

// Copies each field it visits from the view, and marks those that changed.
class FieldFiller
{
public:
    explicit FieldFiller(Gui::GuiModel& model) : m_model(model) {}

    template <typename T> void operator()(std::string_view name, T& shown, const T& view)
    {
        if (SameValue(shown, view))
            return;
        shown = view;
        m_model.Changed(name);
    }

    template <typename Item, typename EachItemField>
    void operator()(std::string_view name, const FieldList<Item, EachItemField>& list, const std::vector<Item>& view)
    {
        if (std::ranges::equal(list.shown, view,
                               [&list](const Item& a, const Item& b) { return SameItem(list, a, b); }))
            return;
        list.shown = view;
        list.records = RecordsOf(view, list.each);
        m_model.Changed(name);
    }

private:
    template <typename Item, typename EachItemField>
    static bool SameItem(const FieldList<Item, EachItemField>& list, const Item& a, const Item& b)
    {
        bool same = true;
        auto compare = [&same](std::string_view /*name*/, const auto& one, const auto& other)
        { same = same && SameValue(one, other); };
        list.each(a, b, compare);
        return same;
    }

    Gui::GuiModel& m_model;
};
} // namespace Client::GameGui
