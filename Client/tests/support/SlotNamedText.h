#pragma once

#include "Render/Frame/ITextDrawer.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"
#include "Render/TextureSlot.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

// A text drawer that remembers the string each text slot was drawn for (front end Task 2, fix round 1). The recorded
// quads name a text by the string the drawer was given, not by what the box's pixels decode to: a text drawn from an
// offset column, centred or over a background has no mark in its column 0, so the decoding gave "" or a run of 0xff and
// a document that drew another string in the same box matched.
namespace Client::Tests
{
class SlotNamedText final : public Render::Frame::ITextDrawer
{
public:
    // `inner` draws into `batch`, which must outlive this.
    SlotNamedText(Render::Frame::ITextDrawer& inner, const Render::SpriteBatch& batch) : m_inner(inner), m_batch(batch)
    {
    }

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
        Noting(text, [&] { m_inner.Draw(x, y, text, style); });
    }
    void DrawClippedAtLeft(int x, int y, std::string_view text, const Render::Text::TextStyle& style) override
    {
        Noting(text, [&] { m_inner.DrawClippedAtLeft(x, y, text, style); });
    }
    void DrawColumns(int x, int y, std::string_view text, const Render::Text::TextStyle& style, int firstColumn,
                     int columns) override
    {
        Noting(text, [&] { m_inner.DrawColumns(x, y, text, style, firstColumn, columns); });
    }
    void DrawColumnsAtPixels(int pixelX, int pixelY, std::string_view text, const Render::Text::TextStyle& style,
                             int firstColumn, int columns) override
    {
        Noting(text, [&] { m_inner.DrawColumnsAtPixels(pixelX, pixelY, text, style, firstColumn, columns); });
    }
    void DrawBoxed(int x, int y, std::string_view text, const Render::Text::TextStyle& style,
                   const Render::Text::BoxShape& box, bool clampY) override
    {
        Noting(text, [&] { m_inner.DrawBoxed(x, y, text, style, box, clampY); });
    }

    // The string the slot was last drawn for.
    [[nodiscard]] std::optional<std::string> TextOf(Render::TextureSlot slot) const
    {
        const auto found = m_names.find(slot.value);
        if (found == m_names.end())
            return std::nullopt;
        return found->second;
    }

private:
    // Runs the draw and names the slots of the quads it added.
    template <typename Draw> void Noting(std::string_view text, Draw&& draw)
    {
        const std::size_t before = m_batch.Vertices().size();
        draw();
        const std::span<const Render::DrawCommand> commands = m_batch.Commands();
        for (auto command = commands.rbegin(); command != commands.rend(); ++command)
        {
            if (command->firstVertex + command->vertexCount <= before)
                break;
            if (command->texture)
                m_names[command->texture->value] = std::string(text);
        }
    }

    Render::Frame::ITextDrawer& m_inner;
    const Render::SpriteBatch& m_batch;
    std::map<std::uint16_t, std::string> m_names;
};
} // namespace Client::Tests
