#include "Gui/GuiZones.h"

#include "Gui/GuiBox.h"
#include "Gui/Season1/Season1Attributes.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/Unit.h>
#include <RmlUi/Core/Variant.h>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr const char* ZoneAttribute = "mu-zone";
constexpr const char* IndexAttribute = "mu-zone-index";
constexpr int NoIndex = -1;

// Its width or height counts 0: not in dp, or not more than 0.
bool IsEmpty(Rml::Element& element, float width, float height)
{
    const auto inDp = [&element](Rml::PropertyId id)
    {
        const Rml::Property* property = element.GetProperty(id);
        return property != nullptr && property->unit == Rml::Unit::DP;
    };
    return !inDp(Rml::PropertyId::Width) || !inDp(Rml::PropertyId::Height) || width <= 0.0f || height <= 0.0f;
}
} // namespace

void GuiZones::Know(std::string_view model, std::vector<std::string> zones)
{
    m_model = std::string(model);
    m_known = std::move(zones);
    m_hasModel = true;
}

void GuiZones::CheckNames(Rml::Element& element)
{
    if (const Rml::Variant* name = element.GetAttribute(ZoneAttribute))
    {
        WarnIfUnknown(name->Get<Rml::String>());
    }
    for (int child = 0; child < element.GetNumChildren(); ++child)
    {
        CheckNames(*element.GetChild(child));
    }
}

void GuiZones::Collect(Rml::Element& document)
{
    m_boxes.clear();
    CollectFrom(document);
}

bool GuiZones::Contains(std::string_view name, int index, glm::vec2 reference) const
{
    return std::ranges::any_of(m_boxes,
                               [name, index, reference](const Box& box)
                               {
                                   return box.name == name && (index < 0 || box.index == index) &&
                                          reference.x >= box.left && reference.x < box.right &&
                                          reference.y >= box.top && reference.y < box.bottom;
                               });
}

std::optional<GuiBox> GuiZones::BoxOf(std::string_view name, int index) const
{
    const auto found = std::ranges::find_if(m_boxes, [name, index](const Box& box)
                                            { return box.name == name && (index < 0 || box.index == index); });
    if (found == m_boxes.end())
    {
        return std::nullopt;
    }
    return GuiBox{.left = found->left, .top = found->top, .right = found->right, .bottom = found->bottom};
}

void GuiZones::CollectFrom(Rml::Element& element)
{
    if (!element.IsVisible())
    {
        return;
    }
    if (const Rml::Variant* name = element.GetAttribute(ZoneAttribute))
    {
        WarnIfUnknown(name->Get<Rml::String>());
        const float left = Reference(element, Rml::PropertyId::Left);
        const float top = Reference(element, Rml::PropertyId::Top);
        const float width = Reference(element, Rml::PropertyId::Width, false);
        const float height = Reference(element, Rml::PropertyId::Height, false);
        const Box& box = m_boxes.emplace_back(Box{.name = name->Get<Rml::String>(),
                                                  .index = element.GetAttribute<int>(IndexAttribute, NoIndex),
                                                  .left = left,
                                                  .top = top,
                                                  .right = left + width,
                                                  .bottom = top + height,
                                                  .empty = IsEmpty(element, width, height)});
        if (m_drawn)
        {
            WarnOfEmpty(box);
        }
    }
    for (int child = 0; child < element.GetNumChildren(); ++child)
    {
        CollectFrom(*element.GetChild(child));
    }
}

void GuiZones::WarnIfUnknown(const std::string& zone)
{
    if (!m_hasModel || std::ranges::find(m_known, zone) != m_known.end() || !m_warnedUnknown.insert(zone).second)
    {
        return;
    }
    Rml::Log::Message(Rml::Log::LT_WARNING, "mu-zone=\"%s\": the model %s has no such zone.", zone.c_str(),
                      m_model.c_str());
}

void GuiZones::WindowDrawn()
{
    if (m_drawn)
    {
        return;
    }
    m_drawn = true;
    std::ranges::for_each(m_boxes, [this](const Box& box) { WarnOfEmpty(box); });
}

void GuiZones::WarnOfEmpty(const Box& box)
{
    if (!box.empty || !m_warned.insert(std::format("{}/{}", box.name, box.index)).second)
    {
        return;
    }
    Rml::Log::Message(Rml::Log::LT_WARNING,
                      "mu-zone=\"%s\": its width and height must be more than 0, in dp; the zone is empty.",
                      box.name.c_str());
}
} // namespace Client::Gui
