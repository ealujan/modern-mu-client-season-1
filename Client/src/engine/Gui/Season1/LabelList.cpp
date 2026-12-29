#include "Gui/Season1/LabelList.h"

#include "Gui/Season1/Season1Attributes.h"
#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// kind, font, left, top and text.
constexpr std::size_t LabelFields = 5;

// The line's fields, apart by tabs; none if they are not five.
std::optional<std::array<std::string_view, LabelFields>> FieldsOf(std::string_view line)
{
    std::array<std::string_view, LabelFields> fields;
    for (std::size_t at = 0; at + 1 < LabelFields; ++at)
    {
        const std::size_t tab = line.find('\t');
        if (tab == std::string_view::npos)
        {
            return std::nullopt;
        }
        fields[at] = line.substr(0, tab);
        line.remove_prefix(tab + 1);
    }
    fields.back() = line;
    return fields;
}

std::optional<ListedLabel> LabelOf(std::string_view line)
{
    const auto fields = FieldsOf(line);
    if (!fields.has_value())
    {
        return std::nullopt;
    }
    const auto& [kind, fontName, left, top, text] = *fields;
    const std::vector<float> place = NumbersOf(std::string(left) + ' ' + std::string(top));
    const std::optional<Render::Text::FontKind> font = FontNamed(fontName);
    if (place.size() != 2 || !font.has_value())
    {
        return std::nullopt;
    }
    return ListedLabel{
        .kind = std::string(kind), .font = *font, .left = place[0], .top = place[1], .text = Rml::String(text)};
}
} // namespace

std::optional<std::vector<ListedLabel>> LabelsOf(const Rml::Element& element)
{
    std::vector<ListedLabel> labels;
    const Rml::String all = element.GetAttribute<Rml::String>("labels", "");
    std::string_view rest = all;
    while (!rest.empty())
    {
        const std::size_t end = std::min(rest.find('\n'), rest.size());
        const std::string_view line = rest.substr(0, end);
        rest.remove_prefix(std::min(end + 1, rest.size()));
        std::optional<ListedLabel> label = LabelOf(line);
        if (!label.has_value())
        {
            WarnAboutAttribute(element, "labels", line, "kind, font, left, top and text, apart by tabs");
            return std::nullopt;
        }
        labels.push_back(*std::move(label));
    }
    return labels;
}
} // namespace Client::Gui
