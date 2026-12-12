#pragma once

#include "EngineApi.h"

#include <string>
#include <string_view>
#include <variant>
#include <vector>

// A window's data as its skin's document sees it, with no RmlUi type: the fields it shows, by name, and the actions it
// may ask for. GuiHost::Open binds it to the document's data model (data-model="<name>"): `{{field}}` and
// `data-attr-x="field"` read the game's own variables, and `data-event-click="action(...)"` queues the action for the
// game's step to take, so a click never runs the game's code in the middle of RmlUi's.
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

using GuiFieldPointer = std::variant<bool*, int*, float*, std::string*, std::vector<std::string>*>;

struct GuiBinding
{
    std::string field;
    GuiFieldPointer pointer;
};

class ENGINE_API GuiModel
{
public:
    explicit GuiModel(std::string name);

    // The variable and the model outlive every window the model is open in.
    void Bind(std::string field, bool* value);
    void Bind(std::string field, int* value);
    void Bind(std::string field, float* value);
    void Bind(std::string field, std::string* value);
    void Bind(std::string field, std::vector<std::string>* value);
    // A data-event the document may call.
    void Action(std::string name);
    // The field's variable changed: the windows the model is open in show it from the host's next Update. A field
    // that is not bound is ignored.
    void Changed(std::string_view field);
    // The actions the documents asked for since the last call, in order.
    [[nodiscard]] std::vector<GuiAction> TakeActions();
    // In the order they were bound.
    [[nodiscard]] std::vector<std::string> Fields() const;
    [[nodiscard]] std::vector<std::string> Actions() const;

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
    std::vector<GuiAction> m_queued;
    std::vector<std::string> m_changed;
};
} // namespace Client::Gui
