#include "Gui/KeypadWindows.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Warehouse/KeypadView.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
namespace
{
constexpr std::string_view KeyZone = "key";
constexpr std::string_view OkZone = "ok";
constexpr std::string_view CancelZone = "cancel";

// A key as `key.<name>` in data-for.
struct EachKeyField
{
    template <typename Key, typename Visit> void operator()(Key& shown, const KeyFields& view, Visit& visit) const
    {
        visit("digit", shown.digit, view.digit);
        visit("look", shown.look, view.look);
    }
};

using KeyRecords = FieldList<KeyFields, EachKeyField>;

template <typename Visit>
void EachKeypadField(KeypadFields& shown, const KeypadFields& view, const KeyRecords& keys, Visit& visit)
{
    visit("title", shown.title, view.title);
    visit("prompt", shown.prompt, view.prompt);
    visit("barLeft", shown.barLeft, view.barLeft);
    visit("barWidth", shown.barWidth, view.barWidth);
    visit("starsLeft", shown.starsLeft, view.starsLeft);
    visit("stars", shown.stars, view.stars);
    visit("keys", keys, view.keys);
    visit("okHovered", shown.okHovered, view.okHovered);
    visit("cancelHovered", shown.cancelHovered, view.cancelHovered);
}

std::string_view KindOfKey(Warehouse::KeyLook look)
{
    switch (look)
    {
    case Warehouse::KeyLook::Hovered:
        return "encima";
    case Warehouse::KeyLook::Pressed:
        return "apretada";
    case Warehouse::KeyLook::Normal:
        break;
    }
    return "normal";
}

KeypadFields FieldsOf(const Warehouse::KeypadView& view)
{
    KeypadFields fields{.title = view.title,
                        .prompt = view.prompt,
                        .barLeft = view.barLeft,
                        .barWidth = view.barWidth,
                        .starsLeft = view.starsLeft,
                        .stars = view.stars,
                        .keys = {},
                        .okHovered = view.okHovered,
                        .cancelHovered = view.cancelHovered};
    for (const Warehouse::KeyView& key : view.keys)
        fields.keys.push_back({.digit = key.digit, .look = std::string(KindOfKey(key.look))});
    return fields;
}

void Read(const DocumentLayers& layers, std::string_view zone, int index, Kernel::LayoutBox& box)
{
    if (const std::optional<Gui::GuiBox> found = layers.ZoneBox(zone, index))
        box = LayoutBoxOf(*found, 0, 0);
}
} // namespace

KeypadModel::KeypadModel()
{
    FieldBinder bind(m_model);
    const KeyRecords keys{.shown = m_shown.keys, .records = m_keys, .each = {}};
    EachKeypadField(m_shown, m_shown, keys, bind);
    for (const std::string_view zone : {KeyZone, OkZone, CancelZone})
        m_model.Zone(std::string(zone));
}

Gui::GuiModel& KeypadModel::Model()
{
    return m_model;
}

void KeypadModel::Fill(const Warehouse::KeypadView& view)
{
    FieldFiller fill(m_model);
    const KeyRecords keys{.shown = m_shown.keys, .records = m_keys, .each = {}};
    EachKeypadField(m_shown, FieldsOf(view), keys, fill);
}

Core::Expected<std::unique_ptr<KeypadWindows>, std::string> KeypadWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<KeypadWindows> windows(new KeypadWindows());
    auto layers = DocumentLayers::Open(host, windows->m_model.Model(), KeypadDocuments);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    windows->m_layers = std::move(layers).Value();
    return windows;
}

KeypadWindows::KeypadWindows() = default;

KeypadWindows::~KeypadWindows() = default;

Kernel::KeypadLayout KeypadWindows::Show(const Warehouse::KeypadView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(0, canvas);
    Kernel::KeypadLayout layout;
    for (std::size_t key = 0; key < layout.keys.size(); ++key)
        Read(*m_layers, KeyZone, static_cast<int>(key), layout.keys[key]);
    Read(*m_layers, OkZone, -1, layout.ok);
    Read(*m_layers, CancelZone, -1, layout.cancel);
    return layout;
}

void KeypadWindows::Draw(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(0, canvas, list);
}
} // namespace Client::GameGui
