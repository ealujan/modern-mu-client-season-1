#include "support/DocumentBar.h"

#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Hud/BarView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextBox.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/SkinDocuments.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"
#include "support/OriginalBarZones.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace Client::Tests
{
namespace
{
constexpr std::size_t QuadIndices = 6;

// The blend and alpha test that draw like `blend` (SpriteBatch::SetBlend's pairs): the ported 2D's blends only, which
// the documents of the bar use.
std::pair<Render::BlendMode, bool> BatchBlendOf(Render::GuiBlend blend)
{
    switch (blend)
    {
    case Render::GuiBlend::AlphaNoTest:
        return {Render::BlendMode::Alpha, false};
    case Render::GuiBlend::Opaque:
        return {Render::BlendMode::Opaque, false};
    case Render::GuiBlend::Additive:
        return {Render::BlendMode::Additive, false};
    case Render::GuiBlend::Alpha:
        return {Render::BlendMode::Alpha, true};
    case Render::GuiBlend::Premultiplied:
        break;
    }
    ADD_FAILURE() << "a premultiplied command is not one the batch draws";
    return {Render::BlendMode::Alpha, true};
}
} // namespace

std::string DecodedGuiText(const FakeTextureStore& store, Render::TextureSlot slot)
{
    const auto text = store.Find(slot);
    return text.has_value() ? DecodedText(text->texture) : std::string("?");
}

std::vector<std::string> DecodedGuiTexts(const Render::GuiDrawList& list, const FakeTextureStore& store)
{
    // A text wider than a texture goes in pieces (a full box of 256 columns, whose letters are the first 43), side by
    // side at the same height: a piece that starts where a full one ends goes on the same text. This is a heuristic:
    // two separate texts of exactly that many letters laid edge to edge at the same height would be joined too.
    constexpr int FullBoxLetters =
        (Render::Text::TextBoxWidth + CodedLetters::LetterWidth - 1) / CodedLetters::LetterWidth;
    constexpr float SameEdge = 0.01f;
    std::vector<std::string> texts;
    bool lastWasFull = false;
    glm::vec2 lastRight{};
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        if (!command.texture.has_value() || !IsGuiText(*command.texture))
            continue;
        std::string text = DecodedGuiText(store, *command.texture);
        if (text.empty())
            continue;
        glm::vec2 left{1e30f, 1e30f};
        glm::vec2 right{-1e30f, -1e30f};
        const auto vertices = list.Vertices(command.mesh);
        for (const std::uint32_t index : list.Indices(command.mesh))
        {
            const glm::vec2 position = vertices[index].position + command.translation;
            left = glm::min(left, position);
            right = glm::max(right, position);
        }
        const bool continues = lastWasFull && !texts.empty() && std::abs(left.x - lastRight.x) < SameEdge &&
                               std::abs(left.y - lastRight.y) < SameEdge;
        lastWasFull = static_cast<int>(text.size()) == FullBoxLetters;
        lastRight = {right.x, left.y};
        if (continues)
            texts.back() += text;
        else
            texts.push_back(std::move(text));
    }
    return texts;
}

DocumentBar::DocumentBar(const std::filesystem::path& dataRoot, const Render::SpriteBatch& sprites,
                         const Ui::Point& mouse)
    : m_sprites(sprites), m_art(dataRoot), m_zones(mouse),
      m_ports{.inZone = m_zones.Ports()->inZone,
              .show = [this](Hud::BarLayer layer, const Hud::BarView& view) { Show(layer, view); }}
{
}

const Hud::BarPorts* DocumentBar::Ports() const
{
    return &m_ports;
}

std::vector<std::string> DocumentBar::Texts() const
{
    std::vector<std::string> texts;
    for (const DocumentLayer& layer : layers)
    {
        for (const DocumentQuad& quad : layer.quads)
        {
            if (!quad.text.empty())
                texts.push_back(quad.text);
        }
    }
    return texts;
}

void DocumentBar::Show(Hud::BarLayer layer, const Hud::BarView& view)
{
    if (layer == Hud::BarLayer::Frente)
        m_zones.Show(view);
    const Core::PixelSize screen = m_sprites.PixelScreen();
    if (!m_documents.has_value())
    {
        m_documents.emplace(screen, CodedLettersFor);
        m_windows = m_documents->OpenWindows<GameGui::BarWindows>();
    }
    else if (screen != m_screen)
        m_documents->host->Resize(screen);
    m_screen = screen;
    if (m_windows == nullptr)
        return;
    const Render::CanvasTransform hud = HudOf(screen);
    m_windows->Show(layer, view, hud);
    m_documents->list.ClearCommands();
    m_windows->Draw(layer, hud, m_documents->list);
    layers.push_back(DocumentLayer{.layer = layer, .batchVertices = m_sprites.Vertices().size(), .quads = Drawn()});
}

std::vector<DocumentQuad> DocumentBar::Drawn() const
{
    const Render::GuiDrawList& list = m_documents->list;
    std::vector<DocumentQuad> quads;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        DocumentQuad quad;
        if (command.texture.has_value() && IsGuiText(*command.texture))
            quad.text = DecodedGuiText(m_documents->store, *command.texture);
        else if (command.texture.has_value())
            quad.slot = m_art.SlotOf(m_documents->store, *command.texture);
        std::tie(quad.blend, quad.alphaTest) = BatchBlendOf(command.blend);
        const auto vertices = list.Vertices(command.mesh);
        const auto indices = list.Indices(command.mesh);
        for (std::size_t first = 0; first + QuadIndices <= indices.size(); first += QuadIndices)
        {
            for (std::size_t corner = 0; corner < QuadIndices; ++corner)
            {
                const Render::GuiVertex& vertex = vertices[indices[first + corner]];
                const glm::vec2 position = vertex.position + command.translation;
                // A ported blend's mesh keeps the batch's y up negated.
                quad.vertices[corner] =
                    Render::SpriteVertex{position.x, -position.y, vertex.uv.x, vertex.uv.y,
                                         Render::Color{vertex.color.r, vertex.color.g, vertex.color.b, vertex.color.a}};
            }
            quads.push_back(quad);
        }
    }
    return quads;
}
} // namespace Client::Tests
