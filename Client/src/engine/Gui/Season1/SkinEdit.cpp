#include "Gui/Season1/SkinEdit.h"

#include "Gui/Season1/SkinLetters.h"
#include "Render/EditRows.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/FontMetrics.h>
#include <RmlUi/Core/Mesh.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Core/RenderManager.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/Types.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
// The caret's width in ems, and how much of its opacity the selection's band has.
constexpr float CaretEms = 0.1f;
constexpr float BandOpacity = 1.0f / 3.0f;
// The share of the box that is seen before a caret that goes back past its left edge, as in the game's field.
constexpr int SeenBefore = 4;

Rml::FontEngineInterface& Fonts()
{
    return *Rml::GetFontEngineInterface();
}

int CaretWidth(int em)
{
    return std::max(1, static_cast<int>(std::lround(static_cast<float>(em) * CaretEms)));
}

Rml::StringView ViewOf(std::string_view text)
{
    return {text.data(), text.data() + text.size()};
}

// How far the first `characters` of `text` go.
int WidthOf(Rml::FontFaceHandle face, std::string_view text, int characters)
{
    const int bytes = Rml::StringUtilities::ConvertCharacterOffsetToByteOffset(ViewOf(text), characters);
    return Fonts().GetStringWidth(face, ViewOf(text.substr(0, static_cast<std::size_t>(bytes))), SkinShaping());
}

// The top of the row `at`, on a whole pixel.
float TopOf(std::size_t at, float rowHeight)
{
    return std::round(static_cast<float>(at) * rowHeight);
}
} // namespace

bool SkinEdit::Render(Rml::RenderManager& render, Rml::Vector2f at, const Shown& shown)
{
    if (!IsMadeOf(shown))
    {
        if (Fonts().GetFontFaceHandle(shown.family, shown.style, shown.weight, shown.em) == 0)
        {
            return false;
        }
        m_shown = shown;
        Make(render);
    }
    const Rml::RenderState state = render.GetState();
    if (!m_shown.multiline)
    {
        CutAtTheBox(render, at);
    }
    m_selection.Render(at);
    for (const Letters& letters : m_letters)
    {
        letters.geometry.Render(at, letters.texture);
    }
    m_caret.Render(at);
    render.SetState(state);
    return true;
}

void SkinEdit::CutAtTheBox(Rml::RenderManager& render, Rml::Vector2f at) const
{
    // A letter may begin before its place, as a j does: the first one is not cut.
    const auto left = static_cast<int>(at.x);
    const Rml::Rectanglei box = Rml::Rectanglei::FromCorners({left - CaretWidth(m_shown.em), 0},
                                                             {left + m_shown.width, render.GetViewport().y});
    const Rml::Rectanglei cut = render.GetScissorRegion();
    render.SetScissorRegion(cut.Valid() ? cut.Intersect(box) : box);
}

bool SkinEdit::IsMadeOf(const Shown& shown) const
{
    return shown == m_shown && std::ranges::all_of(m_faces, [](const Face& face)
                                                   { return Fonts().GetVersion(face.handle) == face.version; });
}

std::vector<SkinEdit::Row> SkinEdit::RowsOf(const Shown& shown)
{
    const std::vector<std::string_view> texts =
        shown.multiline ? Render::EditRowsOf(shown.text) : std::vector<std::string_view>{shown.text};
    const int room = shown.width - CaretWidth(shown.em);
    std::vector<Row> rows;
    int start = 0;
    for (const std::string_view text : texts)
    {
        const auto length = static_cast<int>(Rml::StringUtilities::LengthUTF8(ViewOf(text)));
        const auto faceOf = [&shown](int em)
        { return Fonts().GetFontFaceHandle(shown.family, shown.style, shown.weight, em); };
        int em = shown.em;
        Rml::FontFaceHandle face = faceOf(em);
        while (shown.multiline && em > 1 && WidthOf(face, text, length) > room)
        {
            face = faceOf(--em);
        }
        rows.push_back({.text = text, .face = face, .start = start, .length = length});
        start += length + 1;
    }
    return rows;
}

void SkinEdit::Follow(const Row& row)
{
    const int caret = CaretWidth(m_shown.em);
    const int most = std::max(0, WidthOf(row.face, row.text, row.length) + caret - m_shown.width);
    if (m_shown.caretColumn >= 0)
    {
        const int at = WidthOf(row.face, row.text, std::min(m_shown.caretColumn, row.length));
        if (at < m_start)
        {
            m_start = at - m_shown.width / SeenBefore;
        }
        m_start = std::max(m_start, at + caret - m_shown.width);
    }
    m_start = std::clamp(m_start, 0, most);
}

void SkinEdit::Make(Rml::RenderManager& render)
{
    // Every row is measured first, which puts its letters in the fonts' pages: a page made again after the first
    // row's mesh would leave that mesh without it.
    const std::vector<Row> rows = RowsOf(m_shown);
    if (m_shown.multiline)
    {
        m_start = 0;
    }
    else
    {
        Follow(rows.front());
    }
    MakeTheLetters(render, rows);
    MakeTheMarks(render, rows);
}

void SkinEdit::MakeTheLetters(Rml::RenderManager& render, const std::vector<Row>& rows)
{
    m_letters.clear();
    m_faces.clear();
    for (std::size_t at = 0; at < rows.size(); ++at)
    {
        const Row& row = rows[at];
        const Rml::FontMetrics& metrics = Fonts().GetFontMetrics(row.face);
        const float baseline =
            std::round((m_shown.rowHeight - metrics.ascent - metrics.descent) / 2.0f + metrics.ascent);
        Rml::TexturedMeshList meshes;
        Fonts().GenerateString(render, row.face, {}, ViewOf(row.text),
                               {static_cast<float>(-m_start), TopOf(at, m_shown.rowHeight) + baseline},
                               m_shown.color.ToPremultiplied(m_shown.opacity), m_shown.opacity, SkinShaping(), meshes);
        for (Rml::TexturedMesh& mesh : meshes)
        {
            m_letters.push_back({.geometry = render.MakeGeometry(std::move(mesh.mesh)), .texture = mesh.texture});
        }
        if (std::ranges::find(m_faces, row.face, &Face::handle) == m_faces.end())
        {
            m_faces.push_back({.handle = row.face, .version = Fonts().GetVersion(row.face)});
        }
    }
}

void SkinEdit::MakeTheMarks(Rml::RenderManager& render, const std::vector<Row>& rows)
{
    Rml::Mesh selection;
    Rml::Mesh caret;
    for (std::size_t at = 0; at < rows.size(); ++at)
    {
        const Row& row = rows[at];
        const auto placeOf = [&row, this](int character)
        { return static_cast<float>(WidthOf(row.face, row.text, character) - m_start); };
        const float top = TopOf(at, m_shown.rowHeight);
        const float bottom = TopOf(at + 1, m_shown.rowHeight);
        const int first = std::clamp(m_shown.selectionStart - row.start, 0, row.length);
        const int last = std::clamp(m_shown.selectionEnd - row.start, 0, row.length);
        if (first < last)
        {
            const float left = placeOf(first);
            Rml::MeshUtilities::GenerateQuad(selection, {left, top}, {placeOf(last) - left, bottom - top},
                                             m_shown.caretColor.ToPremultiplied(m_shown.opacity * BandOpacity));
        }
        const bool hasCaret = !m_shown.multiline || static_cast<int>(at) == m_shown.caretRow;
        if (hasCaret && m_shown.caretColumn >= 0)
        {
            Rml::MeshUtilities::GenerateQuad(caret, {placeOf(std::min(m_shown.caretColumn, row.length)), top},
                                             {static_cast<float>(CaretWidth(m_shown.em)), bottom - top},
                                             m_shown.caretColor.ToPremultiplied(m_shown.opacity));
        }
    }
    m_selection = selection ? render.MakeGeometry(std::move(selection)) : Rml::Geometry{};
    m_caret = caret ? render.MakeGeometry(std::move(caret)) : Rml::Geometry{};
}
} // namespace Client::Gui
