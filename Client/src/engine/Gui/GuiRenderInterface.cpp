#include "Gui/GuiRenderInterface.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiMerge.h"
#include "Gui/GuiTextures.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <glm/common.hpp>
#include <glm/ext/matrix_float2x2.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>
#include <glm/ext/vector_int2.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
constexpr float MaxByte = 255.0f;

// The vertex's colour bytes over 255, as the fixed function and OpenGL's normalized attributes read them.
glm::vec4 ColorOfBytes(const Rml::ColourbPremultiplied& colour)
{
    return {static_cast<float>(colour.red) / MaxByte, static_cast<float>(colour.green) / MaxByte,
            static_cast<float>(colour.blue) / MaxByte, static_cast<float>(colour.alpha) / MaxByte};
}

Render::GuiVertex ToGuiVertex(const Rml::Vertex& vertex, const Render::Color* color)
{
    return Render::GuiVertex{.position = {vertex.position.x, vertex.position.y},
                             .color = color != nullptr ? glm::vec4{color->red, color->green, color->blue, color->alpha}
                                                       : ColorOfBytes(vertex.colour),
                             .uv = {vertex.tex_coord.x, vertex.tex_coord.y}};
}

// Each with its own color in `colors`, if it has one there.
std::vector<Render::GuiVertex> ToGuiVertices(Rml::Span<const Rml::Vertex> vertices,
                                             std::span<const Render::Color> colors)
{
    std::vector<Render::GuiVertex> converted;
    converted.reserve(vertices.size());
    for (std::size_t index = 0; index < vertices.size(); ++index)
    {
        converted.push_back(ToGuiVertex(vertices[index], index < colors.size() ? &colors[index] : nullptr));
    }
    return converted;
}

std::vector<std::uint32_t> ToGuiIndices(Rml::Span<const int> indices)
{
    std::vector<std::uint32_t> converted;
    converted.reserve(indices.size());
    for (const int index : indices)
    {
        converted.push_back(static_cast<std::uint32_t>(index));
    }
    return converted;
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

GuiRenderInterface::GuiRenderInterface(GuiTextures& textures, Core::Log& log) : m_textures(textures), m_exact(log) {}

void GuiRenderInterface::Enter(WindowId window, Render::GuiDrawList* list, glm::ivec2 offset)
{
    ReleaseDrawn();
    m_window = window;
    m_list = list;
    m_offset = offset;
}

void GuiRenderInterface::MergeTheDraws()
{
    if (m_window.has_value() && m_list != nullptr)
    {
        m_merge = &m_merges[*m_window];
        m_merge->Begin();
    }
}

void GuiRenderInterface::Leave()
{
    if (m_merge != nullptr)
    {
        m_merge->DrawInto(*m_list);
        m_merge->End();
        m_merge = nullptr;
    }
    m_window.reset();
    m_list = nullptr;
    m_offset = {};
}

void GuiRenderInterface::ForgetTheMerge(WindowId window)
{
    m_merges.erase(window);
}

const Render::GuiDrawList* GuiRenderInterface::Filling() const
{
    return m_list;
}

void GuiRenderInterface::SetGeneratedFilter(Data::Textures::Filter filter)
{
    m_generatedFilter = filter;
}

void GuiRenderInterface::SetBlend(Render::GuiBlend blend)
{
    m_blend = blend;
}

void GuiRenderInterface::ColorsOfNextGeometry(std::span<const Render::Color> colors)
{
    m_colors = colors;
}

void GuiRenderInterface::ColorsDone()
{
    m_colors = {};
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

const std::set<std::string>& GuiRenderInterface::Failed() const
{
    return m_failed;
}

Rml::CompiledGeometryHandle GuiRenderInterface::CompileGeometry(Rml::Span<const Rml::Vertex> vertices,
                                                                Rml::Span<const int> indices)
{
    const Rml::CompiledGeometryHandle handle = m_nextGeometry++;
    Geometry geometry{.vertices = vertices, .indices = indices, .colors = m_exact.For(m_colors, vertices.size())};
    m_geometry.emplace(handle, std::move(geometry));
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
    const bool turns = m_turn != glm::mat2(1.0f);
    const bool turned = turns && !Render::UsesSpriteSpace(m_blend);
    glm::vec2 at{translation.x, translation.y};
    if (turned)
        at = m_turn * at;
    if (turned || !turns)
        at += m_shift;
    at += glm::vec2{m_offset};
    if (m_merge != nullptr)
    {
        if (m_blend == Render::GuiBlend::Premultiplied && !turned)
        {
            AddToTheMerge(geometry, found->second, at, SlotOf(texture));
            return;
        }
        // The ported 2D's draws and the turned ones are not joined: they go over what came before them.
        m_merge->DrawInto(*m_list);
    }
    if (found->second.list != m_list)
    {
        MoveTo(*m_list, found->second);
    }
    m_list->Draw(Render::GuiDrawCommand{
        .mesh = turned ? Turned(found->second) : found->second.mesh,
        .translation = at,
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
    if (m_merge != nullptr && m_merge->Holds(geometry))
    {
        m_merge->DrawInto(*m_list);
    }
    ReleaseMeshes(found->second);
    m_geometry.erase(found);
}

Rml::TextureHandle GuiRenderInterface::LoadTexture(Rml::Vector2i& textureDimensions, const Rml::String& source)
{
    std::optional<GuiTexture> texture = m_textures.Load(source);
    if (texture.has_value())
    {
        m_failed.erase(source);
    }
    else if (IsSkinSource(source))
    {
        texture = EmptyTexel(source);
    }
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

std::optional<GuiTexture> GuiRenderInterface::EmptyTexel(const Rml::String& source)
{
    // RmlUi's own words: a load with this warning counts as failed (GuiHost).
    Rml::Log::Message(Rml::Log::LT_WARNING, "Could not load texture: %s", source.c_str());
    m_failed.insert(source);
    constexpr std::array<std::uint8_t, 4> clear{};
    return m_textures.Generate(clear, {1, 1});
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
        // The list keeps a slot for the commands it has, and what waits to be joined is not one yet.
        if (m_merge != nullptr && m_merge->Uses(*slot))
        {
            m_merge->DrawInto(*m_list);
        }
        m_released.push_back(*slot);
        ReleaseDrawn();
    }
}

void GuiRenderInterface::ReleaseDrawn()
{
    std::erase_if(m_released,
                  [this](Render::TextureSlot slot)
                  {
                      if (StillToDraw(slot))
                      {
                          return false;
                      }
                      m_textures.Release(slot);
                      return true;
                  });
}

bool GuiRenderInterface::StillToDraw(Render::TextureSlot slot) const
{
    std::set<const Render::GuiDrawList*> lists;
    for (const auto& [handle, geometry] : m_geometry)
    {
        if (geometry.list != nullptr)
        {
            lists.insert(geometry.list);
        }
    }
    for (const auto& [window, merge] : m_merges)
    {
        if (merge.List() != nullptr)
        {
            lists.insert(merge.List());
        }
    }
    return std::ranges::any_of(lists, [slot](const Render::GuiDrawList* list) { return list->Uses(slot); });
}

void GuiRenderInterface::EnableScissorRegion(bool enable)
{
    m_scissorEnabled = enable;
}

void GuiRenderInterface::SetScissorRegion(Rml::Rectanglei region)
{
    m_scissor = region;
}

void GuiRenderInterface::SetTransform(const Rml::Matrix4f* transform)
{
    m_turn = glm::mat2(1.0f);
    m_shift = {};
    if (transform == nullptr)
    {
        return;
    }
    const auto x = transform->GetColumn(0);
    const auto y = transform->GetColumn(1);
    const auto origin = transform->GetColumn(3);
    m_turn = glm::mat2(x[0], x[1], y[0], y[1]);
    m_shift = {origin[0], origin[1]};
}

void GuiRenderInterface::ReleaseMeshes(Geometry& geometry)
{
    if (geometry.list == nullptr)
    {
        return;
    }
    geometry.list->ReleaseMesh(geometry.mesh);
    if (geometry.turned.has_value())
    {
        geometry.list->ReleaseMesh(geometry.turned->mesh);
        geometry.turned.reset();
    }
}

Render::GuiMeshId GuiRenderInterface::Turned(Geometry& geometry) const
{
    if (geometry.turned.has_value() && geometry.turned->turn == m_turn)
    {
        return geometry.turned->mesh;
    }
    if (geometry.turned.has_value())
    {
        geometry.list->ReleaseMesh(geometry.turned->mesh);
    }
    std::vector<Render::GuiVertex> vertices = ToGuiVertices(geometry.vertices, geometry.colors);
    for (Render::GuiVertex& vertex : vertices)
    {
        vertex.position = m_turn * vertex.position;
    }
    geometry.turned = {.mesh = geometry.list->AddMesh(std::move(vertices), ToGuiIndices(geometry.indices)),
                       .turn = m_turn};
    return geometry.turned->mesh;
}

void GuiRenderInterface::MoveTo(Render::GuiDrawList& list, Geometry& geometry)
{
    ReleaseMeshes(geometry);
    geometry.mesh = list.AddMesh(ToGuiVertices(geometry.vertices, geometry.colors), ToGuiIndices(geometry.indices));
    geometry.list = &list;
}

void GuiRenderInterface::AddToTheMerge(std::uint64_t handle, Geometry& geometry, glm::vec2 at,
                                       std::optional<Render::TextureSlot> texture)
{
    if (geometry.joinedVertices.empty() && !geometry.vertices.empty())
    {
        geometry.joinedVertices = ToGuiVertices(geometry.vertices, geometry.colors);
        geometry.joinedIndices = ToGuiIndices(geometry.indices);
        geometry.least = geometry.joinedVertices.front().position;
        geometry.most = geometry.least;
        for (const Render::GuiVertex& vertex : geometry.joinedVertices)
        {
            geometry.least = glm::min(geometry.least, vertex.position);
            geometry.most = glm::max(geometry.most, vertex.position);
        }
    }
    m_merge->Add({.geometry = handle,
                  .vertices = geometry.joinedVertices,
                  .indices = geometry.joinedIndices,
                  .least = geometry.least,
                  .most = geometry.most,
                  .at = at,
                  .texture = texture,
                  .scissor = Scissor()});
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
