#include "Gui/DocumentLayers.h"

#include "Core/Expected.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::GameGui
{
Core::Expected<std::unique_ptr<DocumentLayers>, std::string>
DocumentLayers::Open(Gui::GuiHost& host, Gui::GuiModel& model, std::span<const std::string_view> documents,
                     Gui::GuiUnits units, Gui::GuiDebugging debugging)
{
    auto opened = host.OpenSet(documents, model, Gui::GuiInput::Passes, units, debugging);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    std::unique_ptr<DocumentLayers> layers(new DocumentLayers(host));
    layers->m_windows = std::move(opened).Value();
    return layers;
}

Core::Expected<void, std::string> DocumentLayers::OpenEach(Gui::GuiHost& host, std::initializer_list<DocumentSet> sets)
{
    for (const DocumentSet& set : sets)
    {
        auto layers = Open(host, set.model, set.documents, set.units);
        if (!layers.HasValue())
            return Core::Unexpected(std::move(layers).Error());
        set.layers = std::move(layers).Value();
    }
    return {};
}

DocumentLayers::DocumentLayers(Gui::GuiHost& host) : m_host(host) {}

DocumentLayers::~DocumentLayers()
{
    for (const Gui::WindowId window : m_windows)
        m_host.Close(window);
}

void DocumentLayers::Show(std::size_t layer, const Render::CanvasTransform& canvas)
{
    const Gui::WindowId window = m_windows.at(layer);
    if (m_host.CanvasOf(window) != canvas)
        m_host.Place(window, canvas);
    m_host.Update(window);
}

void DocumentLayers::Place(const Render::CanvasTransform& canvas)
{
    for (const Gui::WindowId window : m_windows)
    {
        if (m_host.CanvasOf(window) != canvas)
            m_host.Place(window, canvas);
    }
}

void DocumentLayers::Draw(std::size_t layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_host.Render(m_windows.at(layer), canvas, list);
}

bool DocumentLayers::InZone(std::string_view zone, int index) const
{
    return std::ranges::any_of(m_windows, [this, zone, index](Gui::WindowId window)
                               { return m_host.InZone(window, zone, index); });
}

std::optional<Gui::GuiBox> DocumentLayers::ZoneBox(std::string_view zone, int index) const
{
    for (const Gui::WindowId window : m_windows)
    {
        if (const std::optional<Gui::GuiBox> box = m_host.ZoneBox(window, zone, index); box.has_value())
            return box;
    }
    return std::nullopt;
}

std::optional<Gui::GuiBox> DocumentLayers::ZoneBox(std::size_t layer, std::string_view zone, int index) const
{
    return m_host.ZoneBox(m_windows.at(layer), zone, index);
}
} // namespace Client::GameGui
