#include "Gui/GuiZones.h"

#include "Gui/Season1/Season1Attributes.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Variant.h>

#include <glm/ext/vector_float2.hpp>

#include <algorithm>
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
        m_boxes.push_back(Box{.name = name->Get<Rml::String>(),
                              .index = element.GetAttribute<int>(IndexAttribute, NoIndex),
                              .left = left,
                              .top = top,
                              .right = left + Reference(element, Rml::PropertyId::Width, false),
                              .bottom = top + Reference(element, Rml::PropertyId::Height, false)});
    }
    for (int child = 0; child < element.GetNumChildren(); ++child)
    {
        CollectFrom(*element.GetChild(child));
    }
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
