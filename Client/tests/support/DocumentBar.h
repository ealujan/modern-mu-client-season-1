#pragma once

#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Hud/BarView.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Ui/Widget.h"
#include "support/BarArt.h"
#include "support/SkinDocuments.h"
#include "support/FakeTextureStore.h"
#include "support/OriginalBarZones.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The bar as season1's documents draw it, for the HUD's tests (bar Task 7): ports whose show draws each layer with the
// repository's documents (SkinDocuments, in CodedLetters) on the Hud canvas of the HUD batch's screen, as the game
// scene's do, and keeps what they drew read back as the batch keeps quads: the game's slot of each piece of art
// (BarArt), the letters of a help's text, the blend, and the vertices in GL's pixels with y up. Its zones are the
// table's (OriginalBarPorts) at `mouse`.
namespace Client::Tests
{
struct DocumentQuad
{
    // The game's slot of its art; none for an untextured quad or a text.
    std::optional<std::uint16_t> slot;
    // A text's letters; empty for the rest.
    std::string text;
    Render::BlendMode blend = Render::BlendMode::Alpha;
    bool alphaTest = true;
    // The fan's six, as the batch keeps them: y up, and the colors as floats.
    std::array<Render::SpriteVertex, 6> vertices{};
};

struct DocumentLayer
{
    Hud::BarLayer layer = Hud::BarLayer::Fondo;
    // The HUD batch's vertices when it was shown: where its quads lie in the frame.
    std::size_t batchVertices = 0;
    std::vector<DocumentQuad> quads;
};

// The letters of a GUI text's texture in `store`, drawn in CodedLetters; "?" for a slot it does not hold.
[[nodiscard]] std::string DecodedGuiText(const FakeTextureStore& store, Render::TextureSlot slot);
// The texts of `list`'s commands, in order, read from `store` (the host's). A strip without ink is the text "" (its
// document drew it), a faint one is left out, and the pieces of a text wider than a texture are one, except those of a
// centred line with letters in both and fewer than a full box of them in the first, which stay as two. `metFaint`, if
// given, is set when one is left out.
[[nodiscard]] std::vector<std::string> DecodedGuiTexts(const Render::GuiDrawList& list, const FakeTextureStore& store,
                                                       bool* metFaint = nullptr);

class DocumentBar
{
public:
    // `sprites` is the HUD's batch, whose screen the documents follow; `mouse` the game's mouse on the Hud canvas.
    DocumentBar(const std::filesystem::path& dataRoot, const Render::SpriteBatch& sprites, const Ui::Point& mouse);
    // The ports point at it.
    DocumentBar(const DocumentBar&) = delete;
    DocumentBar& operator=(const DocumentBar&) = delete;
    DocumentBar(DocumentBar&&) = delete;
    DocumentBar& operator=(DocumentBar&&) = delete;
    ~DocumentBar() = default;

    [[nodiscard]] const Hud::BarPorts* Ports() const;
    // The texts the layers drew, in order.
    [[nodiscard]] std::vector<std::string> Texts() const;
    // What it drew, a layer for each show.
    std::vector<DocumentLayer> layers;

private:
    void Show(Hud::BarLayer layer, const Hud::BarView& view);
    [[nodiscard]] std::vector<DocumentQuad> Drawn() const;

    const Render::SpriteBatch& m_sprites;
    BarArt m_art;
    std::optional<SkinDocuments> m_documents;
    // After the documents, which it is released before.
    std::unique_ptr<GameGui::BarWindows> m_windows;
    Core::PixelSize m_screen;
    OriginalBarPorts m_zones;
    Hud::BarPorts m_ports;
};
} // namespace Client::Tests
