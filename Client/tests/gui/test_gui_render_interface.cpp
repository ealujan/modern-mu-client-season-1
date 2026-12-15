#include "Gui/GuiRenderInterface.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiTextures.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "support/FakeTextureStore.h"
#include "support/GameSlotImage.h"
#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <RmlUi/Core/Span.h>
#include <RmlUi/Core/Types.h>
#include <RmlUi/Core/Vertex.h>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace Client::Gui
{
namespace
{
class GuiRenderInterfaceTest : public ::testing::Test
{
protected:
    [[nodiscard]] std::size_t Warnings() const
    {
        return static_cast<std::size_t>(std::ranges::count(m_sink.levels, Core::LogLevel::Warning));
    }

    // Compiles `count` vertices with `colors` as the batch's own floats.
    void Compile(std::size_t count, std::size_t colors)
    {
        const std::vector<Rml::Vertex> vertices(count);
        const std::vector<int> indices{0, 1, 2};
        const std::vector<Render::Color> floats(colors);
        m_render.ColorsOfNextGeometry(floats);
        m_render.CompileGeometry(vertices, indices);
        m_render.ColorsDone();
    }

    Tests::TemporaryFolder m_data{"gui-render-interface"};
    Tests::RecordingSink m_sink;
    Core::Log m_log{m_sink, Core::LogLevel::Debug};
    Tests::FakeTextureStore m_store;
    GuiTextures m_textures{m_store, m_data.Path(), m_log};
    GuiRenderInterface m_render{m_textures, m_log};
};

// The window's art is named by its source: the game's slot as "game:<n>", asked straight as "straight:game:<n>".
TEST_F(GuiRenderInterfaceTest, AGameSlotIsNamedGameInTheWindowsSources)
{
    const Render::TextureSlot mark = Render::FirstGuildMarkTextureSlot;
    ASSERT_TRUE(Tests::PaintTheGameSlot(m_store, mark));
    const WindowId window{1};
    Rml::Vector2i size;

    m_render.Enter(window);
    const Rml::TextureHandle plain = m_render.LoadTexture(size, GameSource(mark));
    const Rml::TextureHandle straight = m_render.LoadTexture(size, "straight:" + GameSource(mark));
    m_render.Leave();

    EXPECT_EQ(plain, mark.value);
    EXPECT_EQ(straight, mark.value);
    EXPECT_EQ(size.x, 8);
    EXPECT_EQ(size.y, 8);
    const std::vector<std::string> sources = m_render.SourcesOf(window);
    EXPECT_EQ(sources, (std::vector<std::string>{"game:" + std::to_string(mark.value),
                                                 "straight:game:" + std::to_string(mark.value)}));
}

// The colors of a geometry whose vertex count is not theirs would be dropped for the bytes, the error the exact colors
// were made to avoid, so it is said once.
TEST_F(GuiRenderInterfaceTest, ColorsOfAnotherCountWarnOnce)
{
    Compile(3, 2);
    Compile(3, 5);

    EXPECT_EQ(Warnings(), 1u);
}

TEST_F(GuiRenderInterfaceTest, ColorsOfTheVertexCountAreSilent)
{
    Compile(3, 3);

    EXPECT_EQ(Warnings(), 0u);
}

TEST_F(GuiRenderInterfaceTest, GeometryWithoutColorsIsSilent)
{
    Compile(3, 0);

    EXPECT_EQ(Warnings(), 0u);
}
} // namespace
} // namespace Client::Gui
