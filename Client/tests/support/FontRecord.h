#pragma once

#include "Core/Expected.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextBox.h"
#include "support/FakeGlyphRasterizer.h"

#include <format>
#include <memory>
#include <set>
#include <string>
#include <string_view>

// The font of each text a GUI host draws (character family): the fake rasterizer's letters and measures are the same in
// every font, so neither the vertices nor the pixels of a document tell one. The host asks for a text's ink once, the
// first time a document draws it, so a test reads a fresh host, with texts that differ from each other.
namespace Client::Tests
{
class FontRecord
{
public:
    // The host's fonts (GuiServices::fonts). The record outlives the host.
    [[nodiscard]] Render::Frame::RasterizerFactory Letters()
    {
        return [this](const Render::ScreenLayout& /*layout*/)
                   -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
        { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<Rasterizer>(m_drawn)); };
    }

    // Each text drawn, as "font: text" with the documents' names of the fonts.
    [[nodiscard]] const std::set<std::string>& Drawn() const
    {
        return m_drawn;
    }

private:
    static std::string_view NameOf(Render::Text::FontKind font)
    {
        switch (font)
        {
        case Render::Text::FontKind::Normal:
            return "normal";
        case Render::Text::FontKind::Bold:
            return "bold";
        case Render::Text::FontKind::BigBold:
            return "bigbold";
        case Render::Text::FontKind::OtherFace12:
            return "other12";
        case Render::Text::FontKind::Credits:
            return "credits";
        }
        return "?";
    }

    class Rasterizer final : public Render::Text::IGlyphRasterizer
    {
    public:
        explicit Rasterizer(std::set<std::string>& drawn) : m_drawn(drawn) {}

        [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font,
                                                       std::string_view text) const override
        {
            return m_fake.Measure(font, text);
        }

        void DrawInk(Render::Text::FontKind font, std::string_view text, int firstColumn,
                     Render::Text::InkMask ink) const override
        {
            m_drawn.insert(std::format("{}: {}", NameOf(font), text));
            m_fake.DrawInk(font, text, firstColumn, ink);
        }

    private:
        std::set<std::string>& m_drawn;
        FakeGlyphRasterizer m_fake;
    };

    std::set<std::string> m_drawn;
};
} // namespace Client::Tests
