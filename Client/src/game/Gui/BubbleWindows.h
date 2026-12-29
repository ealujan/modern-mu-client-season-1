#pragma once

#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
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
    "`bubbles` are the bubbles in draw order, each with its one-line `boxes`, and `places` where each bubble goes, in "
    "the same order. A place's `left` and `top` are pixels of the projected canvas, a box's are pixels from its "
    "bubble's place: moving the element at the place moves the whole bubble. The game holds only each box as it draws "
    "it (`mu-text`'s `boxed` and `clamp-y`), so a place may be past an edge: `heldLeft` and `heldTop` are the place "
    "with the whole bubble held inside the screen by the same rule and over the Hud's bar, for a plate up to 24 pixels "
    "wider than the box at each side and one taller above and below, and `held` tells that it is another place. "
    "A box has `width` box columns and `rows` rows. With `shop` it is a shop owner's header or title, in bold, "
    "lit with `chosen`: `textKind` and `backgroundKind` name the colours of its name, `prefixKind` of text 1104, with "
    "the kinds `cabecera`, `nombre`, `aviso-pk`, `asesino` and `asesino-mayor`. Otherwise `textKind` is `npc`, "
    "`heroe`, "
    "`heroe-menor`, `comun`, `aviso-pk`, `asesino`, `asesino-mayor`, `linea` or `apagada`; `backgroundKind` is "
    "`propio`, `aliado`, `sin-gremio-ambos` (neither has a guild), `rival`, `otro`, `sin-gremio`, `gremio` or "
    "`otro-gremio`; `prefixKind` is `propio`, `aliado`, `sin-gremio-ambos`, `rival` or `otro`, and `swapped` exchanges "
    "text and background under the mouse. The first `prefixColumns` columns "
    "are in the prefix's colour.";
inline constexpr std::string_view ShopSignsContractNotes =
    "`signs` are the signs in draw order, each with its one-line `rows`, and `places` where each sign goes, in the "
    "same order. A place's `left` and `top` are pixels of the projected canvas, a row's are pixels from its sign's "
    "place: moving the element at the place moves the whole sign. The rows are in the `font` `normal` or `bold`. "
    "A row's `kind` is `cabecera`, `nombre`, `linea`, `aviso-pk`, `asesino` or "
    "`asesino-mayor`, lit with `chosen`. `ink` is glColor4f's colour (\"r g b a\") and `mode` the blend (`alpha`, "
    "`opaque` or `additive`) left by what was drawn before the signs.";

// Where a sign goes. A list of its own: the heads move in every frame the camera or their owner does, and
// a change of the list the boxes are made from would run every expression of the document again.
struct HeadPlaceFields
{
    int left = 0;
    int top = 0;

    friend bool operator==(const HeadPlaceFields&, const HeadPlaceFields&) = default;
};

// A bubble's, and where it goes held whole inside the screen; `held` if that is another place. A document reads it for
// every head in every frame, and each field that it reads costs: they need no arithmetic there.
struct BubblePlaceFields
{
    int left = 0;
    int top = 0;
    int heldLeft = 0;
    int heldTop = 0;
    bool held = false;

    friend bool operator==(const BubblePlaceFields&, const BubblePlaceFields&) = default;
};

// One box of a bubble, as the document reads it, at its place from the bubble's.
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

struct BubbleFields
{
    std::vector<BubbleBoxFields> boxes;

    friend bool operator==(const BubbleFields&, const BubbleFields&) = default;
};

struct ShopSignFields
{
    std::vector<ShopSignRowFields> rows;

    friend bool operator==(const ShopSignFields&, const ShopSignFields&) = default;
};

// The heads and their places, one of each for each bubble or sign.
struct BubblesFields
{
    std::vector<BubbleFields> bubbles;
    std::vector<BubblePlaceFields> places;
};

struct ShopSignsFields
{
    std::vector<ShopSignFields> signs;
    std::vector<HeadPlaceFields> places;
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
    // On a canvas of `screen` pixels.
    void Fill(const Chat::BubblesView& view, Core::PixelSize screen);

private:
    Gui::GuiModel m_model{std::string(BubblesModelName)};
    // What the document shows.
    BubblesFields m_shown;
    std::vector<Gui::GuiRecord> m_bubbles;
    std::vector<Gui::GuiRecord> m_places;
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
    std::vector<Gui::GuiRecord> m_signs;
    std::vector<Gui::GuiRecord> m_places;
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
