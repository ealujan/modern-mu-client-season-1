#pragma once

#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/SpriteBatch.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The season1 documents of what is drawn over the heads (interface step 6, family 5): globos.rml (stage 12, the chat
// bubbles), bound to the model "bubbles", and carteles.rml (stage 13, the personal shops' signs), bound to
// "shopSigns". Both are windows of area pixels on the projected canvas, take no input and have no zones: the game keeps
// the right clicks on the boxes its fills write.
namespace Client::GameGui
{
inline constexpr std::string_view BubblesModelName = "bubbles";
inline constexpr std::string_view ShopSignsModelName = "shopSigns";
inline constexpr std::array<std::string_view, 1> BubblesDocuments{"globos"};
inline constexpr std::array<std::string_view, 1> ShopSignsDocuments{"carteles"};

// What contracts.md says of the models besides their fields.
inline constexpr std::string_view BubblesContractNotes =
    "`boxes` are the bubbles' one-line boxes in draw order, a bubble after another: `left` and `top` are pixels of the "
    "projected canvas, `width` box columns and `rows` rows. With `shop` it is a shop owner's header or title, in bold, "
    "lit with `chosen`: `textKind` and `backgroundKind` name the colours of its name, `prefixKind` of text 1104, with "
    "the kinds `cabecera`, `nombre`, `aviso-pk`, `asesino` and `asesino-mayor`. Otherwise `textKind` is `npc`, "
    "`heroe`, "
    "`heroe-menor`, `comun`, `aviso-pk`, `asesino`, `asesino-mayor`, `linea` or `apagada`; `backgroundKind` is "
    "`propio`, `aliado`, `sin-gremio-ambos` (neither has a guild), `rival`, `otro`, `sin-gremio`, `gremio` or "
    "`otro-gremio`; `prefixKind` is `propio`, `aliado`, `sin-gremio-ambos`, `rival` or `otro`, and `swapped` exchanges text and background under the mouse. The first `prefixColumns` columns "
    "are in the prefix's colour.";
inline constexpr std::string_view ShopSignsContractNotes =
    "`rows` are the signs' one-line boxes in draw order, a sign after another, at pixels of the projected canvas, in "
    "the `font` `normal` or `bold`. A row's `kind` is `cabecera`, `nombre`, `linea`, `aviso-pk`, `asesino` or "
    "`asesino-mayor`, lit with `chosen`. `ink` is glColor4f's colour (\"r g b a\") and `mode` the blend (`alpha`, "
    "`opaque` or `additive`) left by what was drawn before the signs.";

// One box of a bubble, as the document reads it.
struct BubbleBoxFields
{
    int left = 0;
    int top = 0;
    int width = 0;
    int rows = 0;
    std::string text;
    bool shop = false;
    bool chosen = false;
    bool swapped = false;
    std::string textKind;
    std::string backgroundKind;
    int prefixColumns = 0;
    std::string prefixKind;
    int clampY = 0;

    friend bool operator==(const BubbleBoxFields&, const BubbleBoxFields&) = default;
};

struct ShopSignRowFields
{
    int left = 0;
    int top = 0;
    int width = 0;
    int rows = 0;
    std::string text;
    std::string font;
    std::string kind;
    bool chosen = false;

    friend bool operator==(const ShopSignRowFields&, const ShopSignRowFields&) = default;
};

struct ShopSignsFields
{
    std::vector<ShopSignRowFields> rows;
    std::string ink = "1 1 1 1";
    std::string mode = "alpha";
};

class GAME_API BubblesModel
{
public:
    BubblesModel();
    // The model keeps pointers to its own variables.
    BubblesModel(const BubblesModel&) = delete;
    BubblesModel& operator=(const BubblesModel&) = delete;
    BubblesModel(BubblesModel&&) = delete;
    BubblesModel& operator=(BubblesModel&&) = delete;
    ~BubblesModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    void Fill(const Chat::BubblesView& view);

private:
    Gui::GuiModel m_model{std::string(BubblesModelName)};
    // What the document shows.
    std::vector<BubbleBoxFields> m_shown;
    std::vector<Gui::GuiRecord> m_boxes;
};

class GAME_API ShopSignsModel
{
public:
    ShopSignsModel();
    ShopSignsModel(const ShopSignsModel&) = delete;
    ShopSignsModel& operator=(const ShopSignsModel&) = delete;
    ShopSignsModel(ShopSignsModel&&) = delete;
    ShopSignsModel& operator=(ShopSignsModel&&) = delete;
    ~ShopSignsModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // With the colour and the blend the batch holds where the signs draw.
    void Fill(const PersonalShop::ShopSignsView& view, const Render::Color& ink, Render::BlendMode blend);

private:
    Gui::GuiModel m_model{std::string(ShopSignsModelName)};
    ShopSignsFields m_shown;
    std::vector<Gui::GuiRecord> m_rows;
};

class GAME_API BubbleWindows
{
public:
    // The skin's two documents (season1's where it lacks one) bound to their models. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<BubbleWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~BubbleWindows();
    BubbleWindows(const BubbleWindows&) = delete;
    BubbleWindows& operator=(const BubbleWindows&) = delete;
    BubbleWindows(BubbleWindows&&) = delete;
    BubbleWindows& operator=(BubbleWindows&&) = delete;

    void ShowTheBubbles(const Chat::BubblesView& view, const Render::CanvasTransform& canvas);
    void DrawTheBubbles(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    void ShowTheSigns(const PersonalShop::ShopSignsView& view, const Render::Color& ink, Render::BlendMode blend,
                      const Render::CanvasTransform& canvas);
    void DrawTheSigns(const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    BubbleWindows();

    // Before the layers, which read them.
    BubblesModel m_bubbles;
    ShopSignsModel m_signs;
    std::unique_ptr<DocumentLayers> m_bubbleLayer;
    std::unique_ptr<DocumentLayers> m_signLayer;
};
} // namespace Client::GameGui
