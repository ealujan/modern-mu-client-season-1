#pragma once

#include "Gui/Season1/BatchGeometry.h"
#include "Gui/Season1/ElementTextDrawer.h"
#include "Gui/Season1/SizedLetters.h"
#include "Render/Frame/TextCacheDrawer.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextStyle.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/PropertyIdSet.h>
#include <RmlUi/Core/Types.h>

#include <cstdint>
#include <optional>
#include <string>

// season1's <mu-text text="..." font="normal|bold|bigbold|other12|credits" text-color="ffffffff"
// background="00000000" mode="premultiplied|alpha|alpha-notest|opaque|additive" tint="r g b a" canvas="..."
// align="left|center|label" box="<columns>" place="design">: a text as 0x554180 draws it. The game's one-bit fonts
// rasterize it whole into 256 × 32 boxes (Render::Text::TextCache, in the GUI text slots), and TextPieces places them
// at the element's left and top in reference units, rounded to whole units, as Render::Frame::TextCacheDrawer draws on
// the element's canvas (at its drawn size on a grown one). The colors are 0xAABBGGRR dwords in hex
// (Render::PackedColor); `tint` is glColor4f's, which multiplies the boxes, or the RCSS property `mu-tint`, which wins;
// `canvas` as <mu-img>'s.
//
// - `text` is UTF-8, as RmlUi reads documents, and the fonts draw the game's Windows-1252 bytes, encoded as XP does
//   (Core::EncodeWindows1252Xp): a letter the code page does not have is a '?' and a warning; a text that is not UTF-8
//   is a warning and draws nothing.
// - `align="center"`: 0x623690's text centered at its left (Render::Text::CenteredAt on the canvas's area).
// - `box="<columns>"`: 0x467060's mode 2, centered in a box of that many reference columns from its left, which
//   Render::PixelsFromReferenceX brings to the area's pixels as 0x554180's callers do; Render::Text::CenterInBox places
//   it, and the background covers the whole box. It wins over `align`.
// - `align="label"`: the text centered in `box` area pixels from its left, in one piece, as a button's label and the
//   credits' lines are (0x5542f0's mode 2): the left of `place="design"` is brought to pixels, and the result's x to
//   the design again. With `align="label"`, `box="area"` is the width of the canvas's whole area.
// - In a window of GuiUnits::AreaPixels, the left and top are pixels of the canvas's area, which the text takes to the
//   640 × 480 design as the windows' code does (Render::Text::DesignX and DesignY on the area), and `box` counts area
//   pixels, as the balloons' lines are: CenterInBox of that many columns. `place="design"` reads the left and top as
//   the design instead, for the texts the original places there, and then `box`, with no `align="label"`, counts
//   reference columns again, as in any other window. With `align="label"` `box` is area pixels in every window.
// - `columns="<first> <width>"`: 0x5542f0's text as the game worked it out, from its pixel column `first` over `width`
//   pixel columns of the area (a negative first shifts it right, as a centered one's). Both are whole numbers, in the
//   area's pixels and not in reference units, and they are the game font's columns (the original's own measure): with
//   `mu-letter-size` a skin's letters show only those columns, so larger letters are cut at them. It wins over `box`
//   and `align`.
// Both measure through the drawer, which on a grown canvas shrinks the measure to the area's size, as the ported
// windows lay their texts out.
//
// Without `mode`, or premultiplied, the boxes and the tint are multiplied by their alpha and drawn as RmlUi draws.
// Another mode is the ported batch's blend and alpha test (BatchGeometry), on boxes in straight colors (the straight
// cache of Season1Services, or a straight texture in the skin's letters) and the tint as it is: what
// Render::Frame::TextCacheDrawer draws in a batch with that blend.
//
// A skin's letters: the RCSS property `mu-letter-size: <em>` (inherited, 0 by default for the game's letters above)
// asks for letters whose em is that many reference units of the letters' scale (Render::ScreenLayout::WindowsScale,
// the one the game's letters grow with), so they follow the interface size as a mockup's do. The game's font is
// rasterized at that many pixels per em, rounded (Season1Services::Letters), and the text is one texture of its own
// size (SizedLetters), drawn pixel for pixel at the nearest pixel of its exact place, not at whole units; `align` and
// `box` place it as above, measured in those letters. A host without fonts at the size draws the game's letters and
// warns once.
namespace Client::Gui
{
class GuiContext;

// Registers `mu-letter-size` with RmlUi, which gives it its id again after each Initialise.
void RegisterLetterSizeProperty();

class MuText final : public Rml::Element
{
public:
    explicit MuText(const Rml::String& tagName);

protected:
    void OnRender() override;
    void OnAttributeChange(const Rml::ElementAttributes& changed) override;
    void OnPropertyChange(const Rml::PropertyIdSet& changed) override;

private:
    // The columns a text in the skin's letters shows, and the area pixel its quad starts at.
    struct LetteredColumns
    {
        int firstColumn = 0;
        int columns = 0;
        double left = 0.0;
    };

    void ReadStyle();
    void ReadAlign();
    void ReadBox();
    void ReadPlace();
    void ReadColumns();
    // Whether the left and top are area pixels: a window of area pixels, and no `place="design"`.
    [[nodiscard]] bool InAreaPixels(const GuiContext& context) const;
    // `align="label"`: the text at (left, top) in the element's units, centered in `box` area pixels.
    void DrawLabelled(Render::Frame::TextCacheDrawer& drawer, const GuiContext& context, int left, int top);
    // The text at (x, y) of the design, as `align` and `box` place it: `box` is `boxPixels` columns of the area.
    void DrawPlaced(Render::Frame::TextCacheDrawer& drawer, int x, int y, int boxPixels);
    // In the skin's letters, if the host has fonts at their size; false to draw the game's. True too, with nothing
    // drawn, for an element RmlUi has no render manager for.
    [[nodiscard]] bool DrawInLetters(const GuiContext& context, Render::GuiBlend blend);
    // As `align` and `box` place the text from area pixel `x`.
    [[nodiscard]] LetteredColumns ColumnsAt(const Render::Text::IGlyphRasterizer& letters, double x,
                                            int boxPixels) const;

    // In Windows-1252; none if the attribute is not UTF-8.
    std::optional<std::string> m_text{std::string()};
    Render::Text::TextStyle m_style;
    bool m_centered = false;
    bool m_labelled = false;
    // Reference columns, or area pixels in a window of them; 0 for no box.
    std::uint32_t m_box = 0;
    bool m_boxIsArea = false;
    bool m_design = false;
    // `columns`: the text from its first column, over `width` pixel columns (0x5542f0's own numbers).
    struct Columns
    {
        int first = 0;
        int width = 0;
    };
    std::optional<Columns> m_columns;
    Render::Color m_tint{};
    // mu-letter-size; 0 or less for the game's letters.
    float m_letterSize = 0.0f;
    Render::SpriteBatch m_batch;
    ElementTextDrawer m_drawer;
    SizedLetters m_letters;
    BatchGeometry m_geometry;
};
} // namespace Client::Gui
