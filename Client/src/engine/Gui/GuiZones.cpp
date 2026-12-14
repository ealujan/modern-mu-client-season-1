#include "Gui/GuiZones.h"

#include "Gui/GuiHost.h"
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
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr const char* ZoneAttribute = "mu-zone";
constexpr const char* IndexAttribute = "mu-zone-index";
constexpr int NoIndex = -1;
} // namespace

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
        const float left = Reference(element, Rml::PropertyId::Left);
        const float top = Reference(element, Rml::PropertyId::Top);
        const Box& box = m_boxes.emplace_back(Box{.name = name->Get<Rml::String>(),
                                                  .index = element.GetAttribute<int>(IndexAttribute, NoIndex),
                                                  .left = left,
                                                  .top = top,
                                                  .right = left + Reference(element, Rml::PropertyId::Width, false),
                                                  .bottom = top + Reference(element, Rml::PropertyId::Height, false)});
        WarnIfEmpty(element, box);
    }
    for (int child = 0; child < element.GetNumChildren(); ++child)
    {
        CollectFrom(*element.GetChild(child));
    }
}

void GuiZones::WarnIfEmpty(Rml::Element& element, const Box& box)
{
    const auto inDp = [&element](Rml::PropertyId id)
    {
        const Rml::Property* property = element.GetProperty(id);
        return property != nullptr && property->unit == Rml::Unit::DP;
    };
    const bool sizeInDp = inDp(Rml::PropertyId::Width) && inDp(Rml::PropertyId::Height);
    if (sizeInDp && box.right > box.left && box.bottom > box.top)
    {
        return;
    }
    const std::string key = std::format("{}/{}", box.name, box.index);
    if (!m_warned.insert(key).second)
    {
        return;
    }
    Rml::Log::Message(Rml::Log::LT_WARNING,
                      "mu-zone=\"%s\": its width and height must be more than 0, in dp; the zone is empty.",
                      box.name.c_str());
}

void WarnAboutUnknownZones(Rml::Element& document, const std::vector<std::string>& zones, std::string_view model)
{
    if (const Rml::Variant* name = document.GetAttribute(ZoneAttribute))
    {
        const auto zone = name->Get<Rml::String>();
        if (std::ranges::find(zones, zone) == zones.end())
        {
            const std::string modelName(model);
            Rml::Log::Message(Rml::Log::LT_WARNING, "mu-zone=\"%s\": the model %s has no such zone.", zone.c_str(),
                              modelName.c_str());
        }
    }
    for (int child = 0; child < document.GetNumChildren(); ++child)
    {
        WarnAboutUnknownZones(*document.GetChild(child), zones, model);
    }
}
} // namespace Client::Gui
