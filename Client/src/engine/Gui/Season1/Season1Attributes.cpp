#include "Gui/Season1/Season1Attributes.h"

#include "Core/Windows1252BestFit.h"
#include "Gui/GuiContext.h"
#include "Gui/GuiTextures.h"
#include "Gui/Season1/Season1Services.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h> // IWYU pragma: keep, the document is an Element
#include <RmlUi/Core/ID.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/PropertyDefinition.h>
#include <RmlUi/Core/PropertyParser.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleSheetSpecification.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Unit.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::string_view GrownSuffix = " grown";
constexpr std::array<std::pair<std::string_view, Render::GuiBlend>, Render::GuiBlendCount> ModeNames{{
    {"premultiplied", Render::GuiBlend::Premultiplied},
    {"alpha", Render::GuiBlend::Alpha},
    {"alpha-notest", Render::GuiBlend::AlphaNoTest},
    {"opaque", Render::GuiBlend::Opaque},
    {"additive", Render::GuiBlend::Additive},
}};
// Each blend has its mode name (the array is as long as the blends are many, so a new blend with no name fails here).
constexpr bool EveryBlendHasAName()
{
    for (std::size_t blend = 0; blend < Render::GuiBlendCount; ++blend)
    {
        if (std::ranges::none_of(ModeNames, [blend](const auto& named)
                                 { return static_cast<std::size_t>(named.second) == blend; }))
        {
            return false;
        }
    }
    return true;
}
static_assert(EveryBlendHasAName(), "a mode name for each GuiBlend");

constexpr std::string_view TintName = "mu-tint";
constexpr std::string_view FloatsParserName = "mu-floats";
constexpr std::size_t TintWithoutAlpha = 3;
constexpr std::size_t TintWithAlpha = 4;
constexpr float MaxByte = 255.0f;
// The property's id, from the registration: RmlUi hands out ids again at each Initialise.
Rml::PropertyId TintId = Rml::PropertyId::Invalid;
Rml::PropertyId GrowthId = Rml::PropertyId::Invalid;
Rml::PropertyId TextColorId = Rml::PropertyId::Invalid;
Rml::PropertyId BackgroundId = Rml::PropertyId::Invalid;
constexpr std::array<std::pair<std::string_view, Render::Canvas>, 10> CanvasNames{{
    {"stretch", Render::Canvas::Stretch},
    {"left", Render::Canvas::Left},
    {"center", Render::Canvas::Center},
    {"right", Render::Canvas::Right},
    {"projected", Render::Canvas::Projected},
    {"scene", Render::Canvas::Scene},
    {"hud", Render::Canvas::Hud},
    {"hud-top", Render::Canvas::HudTop},
    {"left-top", Render::Canvas::LeftTop},
    {"right-top", Render::Canvas::RightTop},
}};

float DpOf(Rml::Element& element, Rml::PropertyId id)
{
    const Rml::Property* property = element.GetProperty(id);
    if (property == nullptr || property->unit != Rml::Unit::DP)
    {
        return 0.0f;
    }
    return property->Get<float>();
}

// The finite number that `text` is, but for the spaces around it.
std::optional<float> FiniteNumberIn(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
    {
        return std::nullopt;
    }
    const std::string_view digits = text.substr(first, text.find_last_not_of(' ') + 1 - first);
    const char* const end = digits.data() + digits.size();
    float number = 0.0f;
    const auto [next, error] = std::from_chars(digits.data(), end, number);
    if (error != std::errc{} || next != end || !std::isfinite(number))
    {
        return std::nullopt;
    }
    return number;
}

std::optional<Render::Canvas> CanvasNamed(std::string_view name)
{
    for (const auto& [named, canvas] : CanvasNames)
    {
        if (named == name)
        {
            return canvas;
        }
    }
    return std::nullopt;
}
} // namespace

float Reference(Rml::Element& element, Rml::PropertyId id, bool withAncestors)
{
    float total = DpOf(element, id);
    if (!withAncestors)
    {
        return total;
    }
    for (Rml::Element* parent = element.GetParentNode(); parent != nullptr && parent != element.GetOwnerDocument();
         parent = parent->GetParentNode())
    {
        total += DpOf(*parent, id);
    }
    return total;
}

Render::CanvasTransform CanvasOf(const Rml::Element& element, const GuiContext& context)
{
    const Rml::String attribute = element.GetAttribute<Rml::String>("canvas", "");
    if (attribute.empty())
    {
        return context.Canvas();
    }
    const std::string_view text(attribute);
    const bool grown = text.ends_with(GrownSuffix);
    const std::optional<Render::Canvas> canvas =
        CanvasNamed(grown ? text.substr(0, text.size() - GrownSuffix.size()) : text);
    if (!canvas.has_value())
    {
        context.Season1().WarnOnce(
            std::format("{} canvas=\"{}\" is not a canvas, drawn on its window's", element.GetTagName(), attribute));
        return context.Canvas();
    }
    const Render::ScreenLayout layout = Render::ScreenLayout::For(context.Canvas().screen);
    return grown ? layout.Grown(*canvas) : layout.Transform(*canvas);
}

bool Changed(const Rml::ElementAttributes& changed, const char* name)
{
    return changed.find(name) != changed.end();
}

std::vector<float> NumbersOf(std::string_view text)
{
    std::vector<float> numbers;
    const char* at = text.data();
    const char* const end = text.data() + text.size();
    while (at != end)
    {
        if (*at == ' ')
        {
            ++at;
            continue;
        }
        float number = 0.0f;
        const auto [next, error] = std::from_chars(at, end, number);
        if (error != std::errc{})
        {
            break;
        }
        numbers.push_back(number);
        at = next;
    }
    return numbers;
}

float NumberOf(const Rml::Element& element, const char* name, float missing)
{
    if (!element.HasAttribute(name))
    {
        return missing;
    }
    const Rml::String value = element.GetAttribute<Rml::String>(name, "");
    const std::optional<float> number = FiniteNumberIn(value);
    if (!number.has_value())
    {
        WarnAboutAttribute(element, name, value, "a number");
    }
    return number.value_or(missing);
}

float ShareOf(const Rml::Element& element, const char* name, float missing)
{
    if (!element.HasAttribute(name))
    {
        return missing;
    }
    const Rml::String value = element.GetAttribute<Rml::String>(name, "");
    const std::optional<float> share = FiniteNumberIn(value);
    if (share.has_value() && *share > 0.0f)
    {
        return *share;
    }
    WarnAboutAttribute(element, name, value, "a number above 0");
    return missing;
}

std::optional<float> NumberAfter(std::string_view text, std::string_view name)
{
    if (!text.starts_with(name) || text.size() <= name.size() || text[name.size()] != ' ')
    {
        return std::nullopt;
    }
    const std::vector<float> numbers = NumbersOf(text.substr(name.size() + 1));
    if (numbers.size() != 1)
    {
        return std::nullopt;
    }
    return numbers.front();
}

std::optional<std::string> Windows1252Of(const Rml::Element& element, const Rml::String& utf8)
{
    std::optional<std::string> encoded = Core::EncodeWindows1252Xp(utf8);
    if (!encoded.has_value())
    {
        Rml::Log::Message(Rml::Log::LT_WARNING, "%s text is not UTF-8, it is not drawn", element.GetTagName().c_str());
        return std::nullopt;
    }
    // XP's fallback for a letter with neither a byte nor a best fit.
    if (std::ranges::count(*encoded, '?') > std::ranges::count(utf8, '?'))
    {
        WarnAboutAttribute(element, "text", utf8, "a letter Windows-1252 does not have is drawn as '?'");
    }
    return encoded;
}

std::optional<Rml::Texture> ArtOf(const Rml::Element& element, Rml::RenderManager& render, Render::GuiBlend blend)
{
    const Rml::String source = element.GetAttribute<Rml::String>("src", "");
    if (source.empty())
    {
        return Rml::Texture{};
    }
    if (IsStraightSource(source))
    {
        WarnAboutAttribute(element, "src", source, "the straight: prefix is not for documents, use mode; not drawn");
        return std::nullopt;
    }
    const Rml::ElementDocument* document = element.GetOwnerDocument();
    const Rml::String path = blend == Render::GuiBlend::Premultiplied ? source : StraightSource(source);
    return render.LoadTexture(path, document != nullptr ? document->GetSourceURL() : "");
}

bool HasSize(const Rml::Texture& texture)
{
    const Rml::Vector2i size = texture.GetDimensions();
    return size.x > 0 && size.y > 0;
}

void WarnAboutAttribute(const Rml::Element& element, std::string_view name, std::string_view value,
                        std::string_view expected)
{
    const std::string warning = std::format("{} {}=\"{}\": {}", element.GetTagName(), name, value, expected);
    Rml::Log::Message(Rml::Log::LT_WARNING, "%s", warning.c_str());
}

std::optional<Render::Text::FontKind> FontNamed(std::string_view name)
{
    using Render::Text::FontKind;
    constexpr std::array<std::pair<std::string_view, FontKind>, 5> FontNames{{
        {"normal", FontKind::Normal},
        {"bold", FontKind::Bold},
        {"bigbold", FontKind::BigBold},
        {"other12", FontKind::OtherFace12},
        {"credits", FontKind::Credits},
    }};
    for (const auto& [named, font] : FontNames)
    {
        if (named == name)
            return font;
    }
    return std::nullopt;
}

std::optional<Render::PackedColor> PackedColorOf(std::string_view hex)
{
    constexpr int Hexadecimal = 16;
    std::uint32_t bits = 0;
    const auto [end, error] = std::from_chars(hex.data(), hex.data() + hex.size(), bits, Hexadecimal);
    if (error != std::errc{} || end != hex.data() + hex.size())
    {
        return std::nullopt;
    }
    return Render::PackedColor{bits};
}

Render::Color ColorOf(std::string_view text)
{
    constexpr std::size_t Channels = 4;
    const std::vector<float> numbers = NumbersOf(text);
    Render::Color color{};
    std::array<float*, Channels> channels{&color.red, &color.green, &color.blue, &color.alpha};
    for (std::size_t channel = 0; channel < Channels && channel < numbers.size(); ++channel)
    {
        *channels[channel] = numbers[channel];
    }
    return color;
}

namespace
{
// `mu-tint: r g b [a]` in glColor4f's floats, read exactly (std::from_chars) as the `tint` attribute is: the ported
// colours (0.7, 0.5...) that no byte over 255 holds. RmlUi's own colours (#rrggbbaa) are bytes.
class FloatsParser final : public Rml::PropertyParser
{
public:
    bool ParseValue(Rml::Property& property, const Rml::String& value,
                    const Rml::ParameterMap& /*parameters*/) const override
    {
        const std::vector<float> numbers = NumbersOf(value);
        if (numbers.size() != TintWithoutAlpha && numbers.size() != TintWithAlpha)
        {
            return false;
        }
        const float alpha = numbers.size() == TintWithAlpha ? numbers[TintWithAlpha - 1] : 1.0f;
        property.value = Rml::Vector4f(numbers[0], numbers[1], numbers[2], alpha);
        // The floats carry no unit of RmlUi's: UNKNOWN marks them, and TintOf tells them from RmlUi's own colours by it
        // and by the VECTOR4 value. It is also RmlUi's "no value" sentinel, so a floats tint is not animated or
        // transitioned (Element::AdvanceAnimations drops UNKNOWN); the tints are fixed by the kind's rule.
        property.unit = Rml::Unit::UNKNOWN;
        return true;
    }
};
} // namespace

void RegisterTintProperty()
{
    // RmlUi keeps the pointer until it shuts down, and forgets it then: each Initialise registers it again.
    static FloatsParser floats;
    Rml::StyleSheetSpecification::RegisterParser(std::string(FloatsParserName), &floats);
    // Unset it has no colour: its default is a keyword, which no rule's colour is.
    TintId = Rml::StyleSheetSpecification::RegisterProperty(std::string(TintName), "none", false)
                 .AddParser("keyword", "none")
                 .AddParser("color")
                 .AddParser(std::string(FloatsParserName))
                 .GetId();
}

void RegisterGrowthProperty()
{
    GrowthId = Rml::StyleSheetSpecification::RegisterProperty("mu-grow", "1", false).AddParser("number").GetId();
}

void RegisterTextColorProperties()
{
    // Unset they have no colour: their default is a keyword, which no rule's colour is.
    TextColorId = Rml::StyleSheetSpecification::RegisterProperty("mu-text-color", "none", false)
                      .AddParser("keyword", "none")
                      .AddParser("color")
                      .GetId();
    BackgroundId = Rml::StyleSheetSpecification::RegisterProperty("mu-background", "none", false)
                       .AddParser("keyword", "none")
                       .AddParser("color")
                       .GetId();
}

namespace
{
std::optional<Render::PackedColor> PackedColorProperty(Rml::Element& element, Rml::PropertyId id)
{
    const Rml::Property* property = element.GetProperty(id);
    if (property == nullptr || property->unit != Rml::Unit::COLOUR)
    {
        return std::nullopt;
    }
    const auto color = property->Get<Rml::Colourb>();
    return Render::PackedColor{static_cast<std::uint32_t>(color.red) | static_cast<std::uint32_t>(color.green) << 8U |
                               static_cast<std::uint32_t>(color.blue) << 16U |
                               static_cast<std::uint32_t>(color.alpha) << 24U};
}
} // namespace

std::optional<Render::PackedColor> TextColorOf(Rml::Element& element)
{
    return PackedColorProperty(element, TextColorId);
}

std::optional<Render::PackedColor> BackgroundOf(Rml::Element& element)
{
    return PackedColorProperty(element, BackgroundId);
}

bool ChangesTextColors(const Rml::PropertyIdSet& changed)
{
    return changed.Contains(TextColorId) || changed.Contains(BackgroundId);
}

Render::Color ColorOfBytes(const Rml::Colourb& color)
{
    return Render::Color{.red = static_cast<float>(color.red) / MaxByte,
                         .green = static_cast<float>(color.green) / MaxByte,
                         .blue = static_cast<float>(color.blue) / MaxByte,
                         .alpha = static_cast<float>(color.alpha) / MaxByte};
}

std::optional<Render::Color> TintOf(Rml::Element& element)
{
    const Rml::Property* property = element.GetProperty(TintId);
    if (property == nullptr)
    {
        return std::nullopt;
    }
    if (property->unit == Rml::Unit::COLOUR)
    {
        return ColorOfBytes(property->Get<Rml::Colourb>());
    }
    if (property->unit == Rml::Unit::UNKNOWN && property->value.GetType() == Rml::Variant::VECTOR4)
    {
        const auto floats = property->Get<Rml::Vector4f>();
        return Render::Color{.red = floats.x, .green = floats.y, .blue = floats.z, .alpha = floats.w};
    }
    return std::nullopt;
}

float GrowthOf(Rml::Element& element)
{
    const Rml::Property* property = element.GetProperty(GrowthId);
    return property == nullptr ? 1.0f : property->Get<float>();
}

Render::GuiBlend BlendOf(const Rml::Element& element, Season1Services& season1)
{
    const Rml::String mode = element.GetAttribute<Rml::String>("mode", "");
    if (mode.empty())
    {
        return Render::GuiBlend::Premultiplied;
    }
    for (const auto& [name, blend] : ModeNames)
    {
        if (name == mode)
        {
            return blend;
        }
    }
    season1.WarnOnce(
        std::format("{} mode=\"{}\" is not premultiplied, alpha, alpha-notest, opaque or additive, drawn premultiplied",
                    element.GetTagName(), mode));
    return Render::GuiBlend::Premultiplied;
}
} // namespace Client::Gui
