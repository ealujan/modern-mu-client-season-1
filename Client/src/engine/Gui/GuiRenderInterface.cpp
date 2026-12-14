#include "Gui/GuiRenderInterface.h"

#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiTextures.h"
#include "Render/GuiDrawList.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_int2.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr std::uint32_t GreenShift = 8;
constexpr std::uint32_t BlueShift = 16;
constexpr std::uint32_t AlphaShift = 24;

Render::GuiVertex ToGuiVertex(const Rml::Vertex& vertex)
{
    const Rml::ColourbPremultiplied& colour = vertex.colour;
    return Render::GuiVertex{.position = {vertex.position.x, vertex.position.y},
                             .premultipliedRgba =
                                 std::uint32_t{colour.red} | std::uint32_t{colour.green} << GreenShift |
                                 std::uint32_t{colour.blue} << BlueShift | std::uint32_t{colour.alpha} << AlphaShift,
                             .uv = {vertex.tex_coord.x, vertex.tex_coord.y}};
}

std::optional<Render::TextureSlot> SlotOf(Rml::TextureHandle texture)
{
    if (texture == 0)
    {
        return std::nullopt;
    }
    return Render::TextureSlot{static_cast<std::uint16_t>(texture)};
}
} // namespace

GuiRenderInterface::GuiRenderInterface(GuiTextures& textures) : m_textures(textures) {}

void GuiRenderInterface::Enter(WindowId window, Render::GuiDrawList* list, glm::ivec2 offset)
{
    m_window = window;
    m_list = list;
    m_offset = offset;
}

void GuiRenderInterface::Leave()
{
    m_window.reset();
    m_list = nullptr;
    m_offset = {};
}

void GuiRenderInterface::SetGeneratedFilter(Data::Textures::Filter filter)
{
    m_generatedFilter = filter;
}

void GuiRenderInterface::SetBlend(Render::GuiBlend blend)
{
    m_blend = blend;
}

std::vector<std::string> GuiRenderInterface::TakeSources(WindowId window)
{
    std::vector<std::string> sources;
    for (auto entry = m_sources.begin(); entry != m_sources.end();)
    {
        if (entry->second != window)
        {
            ++entry;
            continue;
        }
        sources.push_back(entry->first);
        entry = m_sources.erase(entry);
    }
    return sources;
}

std::vector<std::string> GuiRenderInterface::SourcesOf(WindowId window) const
{
    std::vector<std::string> sources;
    for (const auto& [source, owner] : m_sources)
    {
        if (owner == window)
        {
            sources.push_back(source);
        }
    }
    return sources;
}

Rml::CompiledGeometryHandle GuiRenderInterface::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                                Rml::Span<const int> indices)
{
    const Rml::CompiledGeometryHandle handle = m_nextGeometry++;
    m_geometry.emplace(handle, Geometry{.vertices = vertices, .indices = indices});
    return handle;
}

void GuiRenderInterface::RenderGeometry(Rml::CompiledGeometryHandle geometry, Rml::Vector2f translation,
                                        Rml::TextureHandle texture)
{
    const auto found = m_geometry.find(geometry);
    if (m_list == nullptr || found == m_geometry.end())
    {
        return;
    }
    if (found->second.list != m_list)
    {
        MoveTo(*m_list, found->second);
    }
    m_list->Draw(Render::GuiDrawCommand{
        .mesh = found->second.mesh,
        .translation = glm::vec2{translation.x, translation.y} + glm::vec2{m_offset},
        .texture = SlotOf(texture),
        .scissor = Scissor(),
        .blend = m_blend,
    });
}

void GuiRenderInterface::ReleaseGeometry(Rml::CompiledGeometryHandle geometry)
{
    const auto found = m_geometry.find(geometry);
    if (found == m_geometry.end())
    {
        return;
    }
    if (found->second.list != nullptr)
    {
        found->second.list->ReleaseMesh(found->second.mesh);
    }
    m_geometry.erase(found);
}

Rml::TextureHandle GuiRenderInterface::LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source)
{
    const std::optional<GuiTexture> texture = m_textures.Load(source);
    if (!texture.has_value())
    {
        return 0;
    }
    if (m_window.has_value())
    {
        m_sources.insert_or_assign(source, *m_window);
    }
    textureDimensions = Rml::Vector2i(texture->size.width, texture->size.height);
    return texture->slot.value;
}

Rml::TextureHandle GuiRenderInterface::GenerateTexture(Rml::Span<const Rml::byte> source,
                                                       Rml::Vector2i sourceDimensions)
{
    const std::optional<GuiTexture> texture =
        m_textures.Generate(std::span<const std::uint8_t>(source.data(), source.size()),
                            {sourceDimensions.x, sourceDimensions.y}, m_generatedFilter);
    return texture.has_value() ? texture->slot.value : 0;
}

void GuiRenderInterface::ReleaseTexture(Rml::TextureHandle texture)
{
    const std::optional<Render::TextureSlot> slot = SlotOf(texture);
    if (slot.has_value())
    {
        m_textures.Release(*slot);
    }
}

void GuiRenderInterface::EnableScissorRegion(bool enable)
{
    m_scissorEnabled = enable;
}

void GuiRenderInterface::SetScissorRegion(Rml::Rectanglei region)
{
    m_scissor = region;
}

void GuiRenderInterface::MoveTo(Render::GuiDrawList& list, Geometry& geometry)
{
    if (geometry.list != nullptr)
    {
        geometry.list->ReleaseMesh(geometry.mesh);
    }
    std::vector<Render::GuiVertex> vertices;
    vertices.reserve(geometry.vertices.size());
    for (const Rml::Vertex& vertex : geometry.vertices)
    {
        vertices.push_back(ToGuiVertex(vertex));
    }
    std::vector<std::uint32_t> indices;
    indices.reserve(geometry.indices.size());
    for (const int index : geometry.indices)
    {
        indices.push_back(static_cast<std::uint32_t>(index));
    }
    geometry.mesh = list.AddMesh(std::move(vertices), std::move(indices));
    geometry.list = &list;
}

std::optional<Render::GuiScissor> GuiRenderInterface::Scissor() const
{
    if (!m_scissorEnabled)
    {
        return std::nullopt;
    }
    return Render::GuiScissor{.x = m_scissor.Left() + m_offset.x,
                              .y = m_scissor.Top() + m_offset.y,
                              .width = m_scissor.Width(),
                              .height = m_scissor.Height()};
}
} // namespace Client::Gui
