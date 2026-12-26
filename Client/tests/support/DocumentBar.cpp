#include "support/DocumentBar.h"

#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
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

#include <algorithm>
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

// The rectangle a command's mesh covers, moved by its translation, and the largest u and v of its texture it shows.
struct DrawnBox
{
    glm::vec2 left{1e30f, 1e30f};
    glm::vec2 right{-1e30f, -1e30f};
    glm::vec2 shown{0.0f, 0.0f};
};

DrawnBox BoxOf(const Render::GuiDrawList& list, const Render::GuiDrawCommand& command)
{
    DrawnBox box;
    const auto vertices = list.Vertices(command.mesh);
    for (const std::uint32_t index : list.Indices(command.mesh))
    {
        const glm::vec2 position = vertices[index].position + command.translation;
        box.left = glm::min(box.left, position);
        box.right = glm::max(box.right, position);
        box.shown = glm::max(box.shown, vertices[index].uv);
    }
    return box;
}

// Whether the part of a text's texture that its quad shows is one color: a strip with no ink at all. A faint text,
// whose letters the decoder skips for their alpha, is not.
bool HasNoInk(const Data::Textures::Texture& texture, glm::vec2 shown)
{
    constexpr std::size_t RgbaBytes = 4;
    const long columns = std::min(std::lround(shown.x * static_cast<float>(texture.textureWidth)),
                                  static_cast<long>(texture.textureWidth));
    const long rows = std::min(std::lround(shown.y * static_cast<float>(texture.textureHeight)),
                               static_cast<long>(CodedLetters::Height));
    const auto first = texture.pixels.begin();
    for (long row = 0; row < rows; ++row)
    {
        for (long column = 0; column < columns; ++column)
        {
            const auto pixel = first + (row * texture.textureWidth + column) * static_cast<long>(RgbaBytes);
            if (!std::equal(pixel, pixel + static_cast<long>(RgbaBytes), first))
                return false;
        }
    }
    return true;
}
} // namespace

std::string DecodedGuiText(const FakeTextureStore& store, Render::TextureSlot slot)
{
    const auto text = store.Find(slot);
    return text.has_value() ? DecodedText(text->texture) : std::string("?");
}

std::vector<std::string> DecodedGuiTexts(const Render::GuiDrawList& list, const FakeTextureStore& store, bool* metFaint)
{
    // A text wider than a texture goes in pieces side by side at the same height: a piece that starts where a full one
    // (of the letters a texture holds) ends goes on the same text, and so does a strip without letters after one that
    // shows its whole texture, or the letters after such a strip. This is a heuristic: two separate texts laid edge to
    // edge in one of those ways would be joined too. The pieces of a centered line with letters in both, and fewer than
    // a full one in the first, stay apart, as the recordings have them. The blank tiles that go on a faint one are that
    // faint text's: an empty text laid edge to edge with a faint box of a whole texture is left out with it.
    constexpr int FullBoxLetters =
        (Render::Text::TextBoxWidth + CodedLetters::LetterWidth - 1) / CodedLetters::LetterWidth;
    constexpr float WholeTexture = 0.999f;
    constexpr float SameEdge = 0.01f;
    std::vector<std::string> texts;
    bool lastWasFull = false;
    bool lastWasWhole = false;
    glm::vec2 lastRight{};
    std::optional<glm::vec2> faintRight;
    const auto touches = [](glm::vec2 right, glm::vec2 left)
    { return std::abs(left.x - right.x) < SameEdge && std::abs(left.y - right.y) < SameEdge; };
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        if (!command.texture.has_value() || !IsGuiText(*command.texture))
            continue;
        std::string text = DecodedGuiText(store, *command.texture);
        const DrawnBox box = BoxOf(list, command);
        // A faint text is left out; an empty one is a text too, since its strip is drawn.
        const auto loaded = store.Find(*command.texture);
        const bool faint = text.empty() && loaded.has_value() && !HasNoInk(loaded->texture, box.shown);
        if (faint || (text.empty() && faintRight.has_value() && touches(*faintRight, box.left)))
        {
            faintRight = box.shown.x > WholeTexture ? std::optional(glm::vec2{box.right.x, box.left.y}) : std::nullopt;
            if (metFaint != nullptr)
                *metFaint = true;
            continue;
        }
        const bool beside = !texts.empty() && touches(lastRight, box.left);
        const bool continues = beside && (lastWasFull || (lastWasWhole && (text.empty() || texts.back().empty())));
        lastWasFull = static_cast<int>(text.size()) == FullBoxLetters;
        lastWasWhole = box.shown.x > WholeTexture;
        lastRight = {box.right.x, box.left.y};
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
