#pragma once

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Geometry.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Types.h>

#include <string_view>
#include <vector>

// The field of a <mu-edit letters>: its rows, its selection and its caret in a skin's letters, all measured in them.
// The game's field counts letters, and nothing here depends on how wide its own are:
// - a single-line text runs under its box so that the caret is always inside, whatever column the game starts at;
// - a multiline field's rows are the game's, which wraps them in its letters: a row that is wider than the box in the
//   skin's takes smaller ones until it fits.
namespace Client::Gui
{
class SkinEdit
{
public:
    // What the field shows this draw, in pixels. The positions count characters of `text`, as Ui::EditView's.
    struct Shown
    {
        // UTF-8, the rows apart by '\n'.
        Rml::String text;
        bool multiline = false;
        int caretRow = 0;
        // -1 for no caret this draw.
        int caretColumn = -1;
        int selectionStart = 0;
        int selectionEnd = 0;
        int width = 0;
        float rowHeight = 0.0f;
        Rml::String family;
        Rml::Style::FontStyle style = Rml::Style::FontStyle::Normal;
        Rml::Style::FontWeight weight = Rml::Style::FontWeight::Normal;
        int em = 0;
        Rml::Colourb color;
        Rml::Colourb caretColor;
        float opacity = 1.0f;

        friend bool operator==(const Shown&, const Shown&) = default;
    };

    // Draws the field with its corner at `at`. False, with nothing drawn, without a font of the family. The meshes are
    // kept while the field shows the same.
    [[nodiscard]] bool Render(Rml::RenderManager& render, Rml::Vector2f at, const Shown& shown);

private:
    // A face that rows are drawn in, and the version of its pages when they were.
    struct Face
    {
        Rml::FontFaceHandle handle = 0;
        int version = 0;
    };

    // A row of m_shown's text.
    struct Row
    {
        std::string_view text;
        Rml::FontFaceHandle face = 0;
        // The first character's position in the text.
        int start = 0;
        int length = 0;
    };

    struct Letters
    {
        Rml::Geometry geometry;
        Rml::Texture texture;
    };

    [[nodiscard]] static std::vector<Row> RowsOf(const Shown& shown);
    // Leaves the text of a single line that runs out of its box unseen.
    void CutAtTheBox(Rml::RenderManager& render, Rml::Vector2f at) const;
    // Moves the single line's start so that its caret is inside the box, and leaves no room after its end.
    void Follow(const Row& row);
    void Make(Rml::RenderManager& render);
    void MakeTheLetters(Rml::RenderManager& render, const std::vector<Row>& rows);
    void MakeTheMarks(Rml::RenderManager& render, const std::vector<Row>& rows);
    [[nodiscard]] bool IsMadeOf(const Shown& shown) const;

    Shown m_shown;
    // How many pixels of a single-line text are before the box.
    int m_start = 0;
    std::vector<Face> m_faces;
    Rml::Geometry m_selection;
    Rml::Geometry m_caret;
    std::vector<Letters> m_letters;
};
} // namespace Client::Gui
