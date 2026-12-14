#pragma once

#include "Gui/GuiHost.h"

#include <glm/ext/vector_float2.hpp>

#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace Rml
{
class Element;
} // namespace Rml

// The zones a window's document names for the game's steps (GuiHost::InZone): an element with mu-zone="<name>", and
// mu-zone-index="<n>" for one of a list. A zone's box is where season1's elements take their place, in reference units:
// its left and top in dp plus its ancestors' (Reference), its own width and height in dp; a length in another unit
// counts 0, and a zone whose width or height is 0, or is not in dp, is warned about once (the zone is empty). An
// element not shown (its display or visibility, or an ancestor's) is no zone; its pointer-events do not matter.
namespace Client::Gui
{
class GuiZones
{
public:
    // The document's zones as its last layout left them.
    void Collect(Rml::Element& document);
    // Whether `reference` is in a zone of that name, and of that index when it is 0 or more: left and top in, right and
    // bottom out. Zones may overlap, as the original's rectangles do: each answers for itself.
    [[nodiscard]] bool Contains(std::string_view name, int index, glm::vec2 reference) const;
    // The box of the first zone with that name, and that index when it is 0 or more; none if there is none.
    [[nodiscard]] std::optional<GuiBox> BoxOf(std::string_view name, int index) const;

private:
    struct Box
    {
        std::string name;
        int index = -1;
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;
    };

    void CollectFrom(Rml::Element& element);
    // A warning, the first time a zone is seen with a width or height that counts 0.
    void WarnIfEmpty(Rml::Element& element, const Box& box);

    std::vector<Box> m_boxes;
    // The zones already warned about, by name and index: Collect runs at every update.
    std::set<std::string> m_warned;
};

// A warning in RmlUi's log for each mu-zone in `document` that is not among `zones`, the model `model`'s: what GuiHost
// makes a contract error, as RmlUi's warning about a field the model lacks.
void WarnAboutUnknownZones(Rml::Element& document, const std::vector<std::string>& zones, std::string_view model);
} // namespace Client::Gui
