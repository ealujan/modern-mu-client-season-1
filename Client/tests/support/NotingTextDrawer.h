#pragma once

#include "Core/Windows1252BestFit.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"

#include <cstddef>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace Client::Tests
{
// The bytes of a text as hex pairs (the fake letters draw every byte as one block, so the quads name only its length).
inline std::string HexOf(std::string_view text)
{
    std::string hex;
    for (const char letter : text)
        hex += std::format("{:02x}", static_cast<unsigned>(static_cast<unsigned char>(letter)));
    return hex;
}

// A text drawer that notes each text it is given, in draw order, and passes it on (ruling R5: the recording holds
// every drawn text's bytes).
class NotingTextDrawer final : public Render::Frame::ITextDrawer
{
public:
    explicit NotingTextDrawer(Render::Frame::ITextDrawer& inner) : m_inner(inner) {}

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return m_inner.Measure(font, text);
    }
    [[nodiscard]] float LetterGrowth(Render::Text::FontKind font) const override
    {
        return m_inner.LetterGrowth(font);
    }
    void Draw(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        Note(text, style);
        m_inner.Draw(x, y, text, style);
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        Note(text, style);
        m_inner.DrawClippedAtLeft(x, y, text, style);
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        Note(text, style);
        m_inner.DrawColumns(x, y, text, style, firstColumn, columns);
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        Note(text, style);
        m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns);
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        Note(text, style);
        m_inner.DrawBoxed(x, y, text, style, box, clampY);
    }

    // A text a document draws, noted as a draw of it: the view's UTF-8 as the game's bytes.
    void NoteTheDocumentsText(std::string_view utf8)
    {
        Note(Core::EncodeWindows1252Xp(utf8).value_or(std::string()), Render::Text::TextStyle{});
    }

    // The colour the last draw of `text` had; none if it was not drawn.
    [[nodiscard]] std::optional<Render::PackedColor> ColorOf(std::string_view text) const
    {
        const auto style = StyleOf(text);
        return style ? std::optional<Render::PackedColor>(style->colors.text) : std::nullopt;
    }

    // The font and colors the last draw of `text` had; none if it was not drawn.
    [[nodiscard]] std::optional<Render::Text::TextStyle> StyleOf(std::string_view text) const
    {
        const std::string hex = HexOf(text);
        for (std::size_t at = m_drawn.size(); at > 0; --at)
        {
            if (m_drawn[at - 1] == hex)
                return m_styles[at - 1];
        }
        return std::nullopt;
    }

    // The drawn texts, as hex joined by "|" in draw order ("-" with none).
    [[nodiscard]] std::string Drawn() const
    {
        std::string joined;
        for (const std::string& text : m_drawn)
            joined += text + "|";
        return joined.empty() ? "-" : joined;
    }

    // Each drawn text's font, colour and background, in draw order, joined by "|" ("-" with none): the vertices of the
    // fake letters name neither.
    [[nodiscard]] std::string Styles() const
    {
        std::string joined;
        for (const Render::Text::TextStyle& style : m_styles)
            joined += std::format("{}:{:08x}:{:08x}|", static_cast<int>(style.font), Render::BitsOf(style.colors.text),
                                  Render::BitsOf(style.colors.background));
        return joined.empty() ? "-" : joined;
    }

private:
    void Note(std::string_view text, const Render::Text::TextStyle& style)
    {
        m_drawn.push_back(HexOf(text));
        m_styles.push_back(style);
    }

    Render::Frame::ITextDrawer& m_inner;
    std::vector<std::string> m_drawn;
    std::vector<Render::Text::TextStyle> m_styles;
};
} // namespace Client::Tests
