#pragma once

#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/LabelList.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <vector>

// <mu-names labels="..." letters="<share>" fade="<em>" align="left|center|start" canvas="...">: the texts of a
// <mu-labels> in a skin's own letters, each on a plate, where an element each would be too slow (the floor full of
// items). `labels` is <mu-labels>' list. The game measured each text in its own letters and spread the boxes; a name is
// drawn on its box's middle and as tall as its rows, whatever the skin's letters measure. With `align="center"` a
// label's left is that middle, as the picked monster's name is given; with `align="start"` the skin's letters start at
// it, for texts one under another. `canvas` is <mu-img>'s.
//
// The RCSS is the usual one: a name takes the `color`, the `background-color` (its plate), the `opacity`, the
// `font-family` and the `font-weight` of the element's child whose `kind` attribute is its kind, or the element's own
// if there is none. A label in the font `bold` is bold whatever the weight. The letters' em is the share `letters` of
// the box's rows (0.75 without the attribute), so that they grow with the game's. The plate is as wide as the text,
// and at both sides it goes to nothing in `fade` ems (0 without the attribute). Nothing else of the children is drawn.
// The meshes of a name are kept while it is in the list: one that moves only moves.
namespace Client::Gui
{
class MuNames final : public Rml::Element
{
public:
    explicit MuNames(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;

private:
    static constexpr float DefaultLetters = 0.75f;
    // The kind's own weight and bold.
    static constexpr std::size_t Weights = 2;

    // What a label's left is: the left of the box that the game measured, its middle, or where the letters start.
    enum class Align : std::uint8_t
    {
        Left,
        Center,
        Start,
    };

    // What the drawing of a kind's names depends on.
    struct Look
    {
        std::array<Rml::FontFaceHandle, Weights> faces{};
        std::array<int, Weights> versions{};
        Rml::Colourb color;
        Rml::Colourb plate;
        float opacity = 1.0f;
        // The height of the box that the game measured, in pixels.
        float rows = 0.0f;
        // Where the plate goes to nothing, in pixels.
        float fade = 0.0f;
        Render::CanvasTransform canvas;

        friend bool operator==(const Look&, const Look&) = default;
    };

    // Whether two looks differ at most in the versions of the fonts' pages.
    [[nodiscard]] static bool SameButThePages(const Look& one, Look other);

    struct KindLook
    {
        std::string kind;
        Look look;
    };

    struct Letters
    {
        Rml::Geometry geometry;
        Rml::Texture texture;
    };

    // A name's meshes, from the middle of its box's top.
    struct Drawn
    {
        Look look;
        // The width of the box that the game measured, in pixels.
        float boxWidth = 0.0f;
        float lettersWidth = 0.0f;
        Rml::Geometry plate;
        std::vector<Letters> letters;
        bool used = false;
    };

    using Key = std::tuple<std::string, Render::Text::FontKind, Rml::String>;

    [[nodiscard]] static Key KeyOf(const ListedLabel& label);
    // The element's own look first, for a kind with no child, and then each child's.
    [[nodiscard]] std::vector<KindLook> Looks(const Render::CanvasTransform& canvas, float rows);
    // Puts the letters of the names that are to be made, the new ones and those of another look, in the fonts' pages,
    // and then reads the pages' versions: a page made again makes the names of its font again.
    void AskForTheLetters(std::vector<KindLook>& looks, Rml::RenderManager& render) const;
    // How far the middle of a name is from its label's left.
    [[nodiscard]] float MiddleOf(const Drawn& drawn) const;
    // `label`'s meshes, made again if its look is another.
    Drawn& DrawnOf(const ListedLabel& label, const Look& look, Render::Frame::TextCacheDrawer& game,
                   Rml::RenderManager& render);

    std::vector<ListedLabel> m_labels;
    Align m_align = Align::Left;
    // The em in shares of the box's rows, and the fade in ems.
    float m_letters = DefaultLetters;
    float m_fade = 0.0f;
    std::map<Key, Drawn> m_drawn;
    // To measure the game's letters.
    Render::SpriteBatch m_batch;
    ElementTextDrawer m_drawer;
};
} // namespace Client::Gui
