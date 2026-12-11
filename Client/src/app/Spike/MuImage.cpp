#include "Spike/MuImage.h"

#include "Math/OriginalRotation.h"
#include "Math/X87.h"
#include "Render/CanvasTransform.h"
#include "Render/ReferenceScreen.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Property.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Math.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/TypeConverter.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float3.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <string_view>
#include <utility>

namespace Client::App::Spike
{
namespace
{
Render::CanvasTransform& CanvasNow()
{
    static Render::CanvasTransform canvas;
    return canvas;
}

// A length as the document writes it, in dp, which are the reference's units: a px value (the document's own place
// on the window) is not part of the reference and is left out.
float DpOf(Rml::Element& element, Rml::PropertyId id)
{
    const Rml::Property* property = element.GetProperty(id);
    if (property == nullptr || property->unit != Rml::Unit::DP)
        return 0.0f;
    return property->Get<float>();
}

} // namespace

// The element's left or top in reference units: its own and every positioned ancestor's, up to the document, added
// in float as the ported adds a place. Width and height are the element's own.
float Reference(Rml::Element& element, Rml::PropertyId id, bool withAncestors)
{
    float total = DpOf(element, id);
    if (!withAncestors)
        return total;
    for (Rml::Element* parent = element.GetParentNode(); parent != nullptr && parent != element.GetOwnerDocument();
         parent = parent->GetParentNode())
        total += DpOf(*parent, id);
    return total;
}

const Render::CanvasTransform& Canvas()
{
    return CanvasNow();
}

void SetMuCanvas(const Render::CanvasTransform& canvas)
{
    CanvasNow() = canvas;
}

MuImage::MuImage(const Rml::String& name) : Rml::Element(name) {}

void MuImage::ReadRect()
{
    m_hasRect = false;
    m_hasUv = false;
    Rml::StringList uv;
    Rml::StringUtilities::ExpandString(uv, GetAttribute<Rml::String>("uv", ""), ' ');
    if (uv.size() == 4)
    {
        for (std::size_t k = 0; k < 4; ++k)
            m_uv[k] = std::strtof(uv[k].c_str(), nullptr);
        m_hasUv = true;
    }
    const Rml::String text = GetAttribute<Rml::String>("rect", "");
    Rml::StringList values;
    Rml::StringUtilities::ExpandString(values, text, ' ');
    if (values.size() != 4)
        return;
    const Rml::Vector2f position{Rml::FromString(values[0], 0.0f), Rml::FromString(values[1], 0.0f)};
    const Rml::Vector2f size{Rml::FromString(values[2], 0.0f), Rml::FromString(values[3], 0.0f)};
    m_rect = Rml::Rectanglef::FromPositionSize(position, size);
    m_hasRect = true;
}

void MuImage::OnAttributeChange(const Rml::ElementAttributes& changed)
{
    Rml::Element::OnAttributeChange(changed);
    if (changed.find("src") != changed.end() || changed.find("tint") != changed.end())
        m_textureDirty = true;
    if (changed.find("rect") != changed.end() || changed.find("uv") != changed.end())
    {
        ReadRect();
        m_geometryDirty = true;
    }
    if (changed.find("shape") != changed.end())
    {
        ReadShape();
        m_geometryDirty = true;
    }
}

void MuImage::OnPropertyChange(const Rml::PropertyIdSet& changed)
{
    Rml::Element::OnPropertyChange(changed);
    if (changed.Contains(Rml::PropertyId::ImageColor) || changed.Contains(Rml::PropertyId::Opacity))
        m_geometryDirty = true;
}

void MuImage::OnRender()
{
    Rml::RenderManager* render = GetRenderManager();
    if (render == nullptr)
        return;
    if (m_textureDirty)
    {
        const Rml::ElementDocument* document = GetOwnerDocument();
        // A tint goes to the renderer with the slot (slot:<n>:<blend>:<r>,<g>,<b>): its floats, as the ported glColor.
        Rml::String source = GetAttribute<Rml::String>("src", "");
        Rml::String tint = GetAttribute<Rml::String>("tint", "");
        m_tinted = !tint.empty();
        if (m_tinted)
        {
            for (char& c : tint)
                c = c == ' ' ? ',' : c;
            source += ":" + tint;
        }
        m_texture = render->LoadTexture(source, document != nullptr ? document->GetSourceURL() : Rml::String());
        m_textureDirty = false;
        m_geometryDirty = true;
    }
    // The place in reference units, as written (Reference), scaled to pixels as Render::FanCorners scales the ported
    // quad: ScaleX and ScaleY with the original's float inverses, y up from the area's bottom (H − y in double,
    // stored as float), moved by the canvas's GL shift, the fan 0 1 2 / 0 2 3 over top left, bottom left, bottom
    // right, top right. The renderer draws a game slot with the ported's projection, so the same vertices give the
    // same pixels, ties between two texels included.
    const Rml::Vector2f place{Reference(*this, Rml::PropertyId::Left), Reference(*this, Rml::PropertyId::Top)};
    const Rml::Vector2f extent{Reference(*this, Rml::PropertyId::Width, false),
                               Reference(*this, Rml::PropertyId::Height, false)};
    const Render::CanvasTransform& canvas = Canvas();
    if (m_geometryDirty || place != m_builtPlace || extent != m_builtExtent || canvas != m_builtCanvas)
    {
        const Rml::Vector2f dimensions(Rml::Math::Max(m_texture.GetDimensions(), Rml::Vector2i(1)));
        Rml::Vector2f topLeft{0.0f, 0.0f};
        Rml::Vector2f bottomRight{1.0f, 1.0f};
        if (m_hasUv)
        {
            topLeft = {m_uv[0], m_uv[1]};
            bottomRight = {m_uv[0] + m_uv[2], m_uv[1] + m_uv[3]};
        }
        else if (m_hasRect)
        {
            topLeft = m_rect.TopLeft() / dimensions;
            bottomRight = m_rect.BottomRight() / dimensions;
        }
        const Rml::ComputedValues& computed = GetComputedValues();
        const Rml::ColourbPremultiplied colour = m_tinted ? Rml::ColourbPremultiplied(255, 255, 255, 255)
                                                          : computed.image_color().ToPremultiplied(computed.opacity());
        m_geometry = render->MakeGeometry(MeshOf(place, extent, topLeft, bottomRight, colour));
        m_builtPlace = place;
        m_builtExtent = extent;
        m_builtCanvas = canvas;
        m_geometryDirty = false;
    }
    m_geometry.Render(Rml::Vector2f(0.0f, 0.0f), m_texture);
}

void MuImage::ReadShape()
{
    const Rml::String shape = GetAttribute<Rml::String>("shape", "");
    m_pixels = shape == "pixels";
    m_degrees.reset();
    constexpr std::string_view Rotated = "rotated ";
    if (shape.starts_with(Rotated))
        m_degrees = std::strtof(shape.c_str() + Rotated.size(), nullptr);
}

Rml::Mesh MuImage::MeshOf(Rml::Vector2f place, Rml::Vector2f extent, Rml::Vector2f topLeft, Rml::Vector2f bottomRight,
                          Rml::ColourbPremultiplied colour) const
{
    const Render::CanvasTransform& canvas = Canvas();
    const glm::vec2 shift = canvas.GlShift();
    Rml::Mesh mesh;
    mesh.indices = {0, 1, 2, 0, 2, 3};
    const std::array<Rml::Vector2f, 4> uvs{Rml::Vector2f{topLeft.x, topLeft.y}, Rml::Vector2f{topLeft.x, bottomRight.y},
                                           Rml::Vector2f{bottomRight.x, bottomRight.y},
                                           Rml::Vector2f{bottomRight.x, topLeft.y}};
    if (m_degrees)
    {
        // SpriteBatch::RotatedQuad (0x621cc0): the center and the size in pixels with y up, the corners (−w/2, h/2),
        // (−w/2, −h/2), (w/2, −h/2) and (w/2, h/2) turned and added to the center in float.
        const float centerX = Render::ScaleX(place.x, canvas.area);
        const float centerY = Math::F32(static_cast<double>(canvas.area.height) -
                                        static_cast<double>(Render::ScaleY(place.y, canvas.area)));
        const float halfLeft = Math::F32(static_cast<double>(Render::ScaleX(extent.x, canvas.area)) * -0.5);
        const float halfRight = Math::F32(static_cast<double>(Render::ScaleX(extent.x, canvas.area)) * 0.5);
        const float halfTop = Math::F32(static_cast<double>(Render::ScaleY(extent.y, canvas.area)) * 0.5);
        const float halfBottom = Math::F32(static_cast<double>(Render::ScaleY(extent.y, canvas.area)) * -0.5);
        const std::array<glm::vec3, 4> local{glm::vec3(halfLeft, halfTop, 0.0f), glm::vec3(halfLeft, halfBottom, 0.0f),
                                             glm::vec3(halfRight, halfBottom, 0.0f),
                                             glm::vec3(halfRight, halfTop, 0.0f)};
        const Math::OriginalMatrix spin = Math::OriginalAngleMatrix({0.0f, 0.0f, *m_degrees});
        for (std::size_t k = 0; k < local.size(); ++k)
        {
            const glm::vec3 turned = Math::OriginalVectorRotate(local[k], spin);
            const float x = Math::F32(static_cast<double>(centerX) + static_cast<double>(turned.x));
            const float y = Math::F32(static_cast<double>(centerY) + static_cast<double>(turned.y));
            mesh.vertices.push_back(Rml::Vertex{{x + shift.x, y + shift.y}, colour, uvs[k]});
        }
        return mesh;
    }
    const float x = m_pixels ? place.x : Render::ScaleX(place.x, canvas.area);
    const float y = m_pixels ? place.y : Render::ScaleY(place.y, canvas.area);
    const float width = m_pixels ? extent.x : Render::ScaleX(extent.x, canvas.area);
    const float height = m_pixels ? extent.y : Render::ScaleY(extent.y, canvas.area);
    const double topInTheStack = static_cast<double>(canvas.area.height) - static_cast<double>(y);
    const float left = x + shift.x;
    const float right = x + width + shift.x;
    const float top = static_cast<float>(topInTheStack) + shift.y;
    const float bottom = static_cast<float>(topInTheStack - static_cast<double>(height)) + shift.y;
    const std::array<Rml::Vector2f, 4> corners{Rml::Vector2f{left, top}, Rml::Vector2f{left, bottom},
                                               Rml::Vector2f{right, bottom}, Rml::Vector2f{right, top}};
    for (std::size_t k = 0; k < corners.size(); ++k)
        mesh.vertices.push_back(Rml::Vertex{corners[k], colour, uvs[k]});
    return mesh;
}

void RegisterMuImage()
{
    static Rml::ElementInstancerGeneric<MuImage> instancer;
    Rml::Factory::RegisterElementInstancer("mu-img", &instancer);
}
} // namespace Client::App::Spike
