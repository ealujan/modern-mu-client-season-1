#pragma once

#include "EngineApi.h"

#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

// A window's data as its skin's document sees it, with no RmlUi type: the fields it shows, by name, and the actions it
// may ask for. GuiHost::Open binds it to the document's data model (data-model="<name>"): `{{field}}` and
// `data-attr-x="field"` read the game's own variables, and `data-event-click="action(...)"` queues the action for the
// game's step to take, so a click never runs the game's code in the middle of RmlUi's.
//
// A document reads the fields and cannot write them: the game's variables change only through an action it validates.
// A document that tries (`data-value`, `data-checked` or `data-event-click="field = 1"`) still loads, and the
// assignment has no effect: RmlUi logs a warning when it is tried, and the variable and the game's step see nothing.
// A list field is shown from the window's copy, taken again at each Changed, and an assignment to one of its items
// changes the copy only, until then. A record list is shown from the window's copy too.
//
// RmlUi writes a float into a text with three decimals at most (`'orb ' + f` is "orb 0.1" for 0.1f and for the float
// after it): a float that must reach a season1 attribute whole is bound with BindExact, and so is a float in a record.
namespace Client::Gui
{
// A data expression has one kind of number: a whole one arrives as int, any other as float.
using GuiValue = std::variant<bool, int, float, std::string>;

struct GuiAction
{
    std::string name;
    std::vector<GuiValue> arguments;

    friend bool operator==(const GuiAction&, const GuiAction&) = default;
};

struct GuiRecord;

// A list of records inside a record, by name: a document reads it with a data-for of its own, `item.<name>`.
struct GuiSublist
{
    std::string name;
    std::vector<GuiRecord> records;
};

// An item of a record list: its fields by name, which a document reads as `item.<name>` in data-for, and its lists.
struct GuiRecord
{
    std::vector<std::pair<std::string, GuiValue>> fields;
    std::vector<GuiSublist> lists{};
};

// A float the documents read as the shortest text that reads back as the same float.
struct GuiExactFloat
{
    float* value = nullptr;
};

// A list inside each record of a list, and the fields a document may read of its items.
struct GuiItemList
{
    std::string name;
    std::vector<std::string> itemFields;
};

// A list of records and what a document may read of each item: its fields and its lists.
struct GuiRecordList
{
    std::vector<GuiRecord>* records = nullptr;
    std::vector<std::string> itemFields;
    std::vector<GuiItemList> itemLists{};
};

using GuiFieldPointer =
    std::variant<bool*, int*, float*, std::string*, std::vector<std::string>*, GuiExactFloat, GuiRecordList>;

struct GuiBinding
{
    std::string field;
    GuiFieldPointer pointer;
};

// "a, b, c": the names in a message, in the order given.
[[nodiscard]] ENGINE_API std::string JoinedNames(const std::vector<std::string>& names);

class ENGINE_API GuiModel
{
public:
    explicit GuiModel(std::string name);
    // The host keeps a pointer to the model and its callbacks a reference: it stays where it was made.
    GuiModel(const GuiModel&) = delete;
    GuiModel& operator=(const GuiModel&) = delete;
    GuiModel(GuiModel&&) = delete;
    GuiModel& operator=(GuiModel&&) = delete;
    ~GuiModel() = default;

    // The variable and the model outlive every window the model is open in. A field is bound once: binding its name
    // again is a programming error (an assert in a Debug build; the first binding stays in the others).
    void Bind(std::string field, bool* value);
    void Bind(std::string field, int* value);
    void Bind(std::string field, float* value);
    void Bind(std::string field, std::string* value);
    void Bind(std::string field, std::vector<std::string>* value);
    // Read as std::format's "{}" writes it, the shortest text that reads back as the same float ("0.1", "nan", "-0").
    void BindExact(std::string field, float* value);
    // A document reads an item's `itemFields` and `itemLists`, the contract's, and no other; a float in a record reads
    // as BindExact's. A record that lacks one of them shows nothing there, with a warning.
    void Bind(std::string field, std::vector<GuiRecord>* value, std::vector<std::string> itemFields,
              std::vector<GuiItemList> itemLists = {});
    // A data-event the document may call.
    void Action(std::string name);
    // A zone the documents may name (mu-zone="<name>"), for GuiHost::InZone. A document naming another is a contract
    // error, as a field the model lacks is.
    void Zone(std::string name);
    // The field's variable changed: the windows the model is open in show it from the host's next Update (or from
    // their own, GuiHost::Update(window)). A field that is not bound is a programming error (an assert in a Debug
    // build; ignored in the others).
    void Changed(std::string_view field);
    // The actions the documents asked for since the last call, in order.
    [[nodiscard]] std::vector<GuiAction> TakeActions();
    // In the order they were bound.
    [[nodiscard]] std::vector<std::string> Fields() const;
    [[nodiscard]] std::vector<std::string> Actions() const;
    [[nodiscard]] std::vector<std::string> Zones() const;

    // GuiHost's side: what it binds, where a document's action goes, and the fields to refresh.
    [[nodiscard]] const std::string& Name() const;
    [[nodiscard]] const std::vector<GuiBinding>& Bindings() const;
    void Queue(GuiAction action);
    // The fields Changed named since the last call, each once.
    [[nodiscard]] std::vector<std::string> TakeChanged();

private:
    void Add(std::string field, GuiFieldPointer pointer);

    std::string m_name;
    std::vector<GuiBinding> m_bindings;
    std::vector<std::string> m_actions;
    std::vector<std::string> m_zones;
    std::vector<GuiAction> m_queued;
    std::vector<std::string> m_changed;
};
} // namespace Client::Gui
