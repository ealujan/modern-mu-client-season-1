#pragma once

#include "Gui/GuiBox.h"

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
// mu-zone-index="<n>" for one of a list. A zone's box is where season1's elements take their place, in the window's
// units (reference units, or area pixels in GuiUnits::AreaPixels): its left and top in dp plus its ancestors'
// (Reference), its own width and height in dp; a length in another unit counts 0, and a zone whose width or height is
// 0, or is not in dp, is empty: it is warned about once, when the window is first drawn or at any later layout (a
// document is loaded while its model still has its first values, so a box the game sizes is 0 until then). An element
// not shown (its display or visibility, or an ancestor's) is no zone; its pointer-events do not matter.
namespace Client::Gui
{
class GuiZones
{
public:
    // The model whose zones the document may name: a zone it names that is not among `zones` is warned about, once
    // for each name, in RmlUi's log (what GuiHost makes a contract error, as RmlUi's warning about a field the model
    // lacks). Without it no name is checked.
    void Know(std::string_view model, std::vector<std::string> zones);
    // Every mu-zone name in `document` as it is now, shown or not. A data-for's contents are not in the document
    // until its list has items, so a zone named in one is checked by Collect when its copy first appears.
    void CheckNames(Rml::Element& element);
    // The document's zones as its last layout left them.
    void Collect(Rml::Element& document);
    // The window is drawn: the game has given its model the values, so a zone still empty is the document's.
    void WindowDrawn();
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
        bool empty = false;
    };

    void CollectFrom(Rml::Element& element);
    // A warning, the first time for each name and index.
    void WarnOfEmpty(const Box& box);
    void WarnIfUnknown(const std::string& zone);

    std::vector<Box> m_boxes;
    // The zones already warned about, by name and index: Collect runs at every update.
    std::set<std::string> m_warned;
    bool m_drawn = false;
    bool m_hasModel = false;
    std::string m_model;
    std::vector<std::string> m_known;
    std::set<std::string> m_warnedUnknown;
};
} // namespace Client::Gui
