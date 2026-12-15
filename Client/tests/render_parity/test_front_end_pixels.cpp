#include "Core/PixelSize.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The front end's art (the login's and the selection's) drawn by season1's documents is the ported drawing's, pixel for
// pixel (the spec's "0 pixels of difference"): the recorded quads of a state (data/front-end/quads.txt) go through
// SpriteBatch with the art the game's texture sets load, the documents' pieces through the GUI with the art GuiTextures
// loaded, over a black world, on OpenGL and on SDL GPU, at both sizes. The vertex checks of test_season1_login cannot
// see how a texture is sampled: the credits' illustrations and logo are LinearClamp in the game's sets and the Esc
// window's stone and sides, and the list's description box, are NearestRepeat. Every selection state is compared (the
// login's art is a sample of eleven states: one of each window and the bar's three). The texts are left out of both
// sides: the recording names a ported text only by its string, with no letters to draw, and the documents cut it in
// tiles by their boxes (the balloons' lines at both sides), so a picture of them cannot be made on the ported side. The
// vertex tests compare their places, colors and blend, and the letters tile by tile
// (ExpectTheSameVerticesAsTheRecordedTexts).
namespace Client::Tests
{
namespace
{
// The login's states compared (each window's art: the credits, the Esc window, the list, the bar with its three button
// states, the account window and a notice, the document the selection's notices share), and every state of the
// selection: all 39 draw art or text (the vertex test and the texts' tests cover the letters).
constexpr std::array<std::string_view, 11> LoginStates{"credits-open",  "credits-mid-fade",  "escape-login",
                                                       "list-group-20", "list-group-12",     "list-hovered-server",
                                                       "bar",           "bar-menu-hover",    "bar-credit-pressed",
                                                       "login-empty",   "notice-server-full"};

// The selection's states that draw no art to compare: `create-base` is the darkening black over the black world and
// `balloons-first-frame` draws nothing (no balloon is shown on a first frame). Both pictures are black, and equal.
constexpr std::array<std::string_view, 2> StatesWithoutArt{"create-base", "balloons-first-frame"};

bool IsCompared(const FrontEndState& state)
{
    return state.group == FrontEndScreen::Selection || std::ranges::find(LoginStates, state.name) != LoginStates.end();
}

bool HasNoArt(const FrontEndState& state)
{
    return std::ranges::find(StatesWithoutArt, state.name) != StatesWithoutArt.end();
}

Render::Color ColorOf(const std::array<std::uint32_t, 4>& bits)
{
    return Render::Color{.red = std::bit_cast<float>(bits[0]),
                         .green = std::bit_cast<float>(bits[1]),
                         .blue = std::bit_cast<float>(bits[2]),
                         .alpha = std::bit_cast<float>(bits[3])};
}

Render::QuadCorner CornerOf(const DrawnVertex& vertex)
{
    return Render::QuadCorner{.x = std::bit_cast<float>(vertex.bits[0]),
                              .y = std::bit_cast<float>(vertex.bits[1]),
                              .u = std::bit_cast<float>(vertex.bits[2]),
                              .v = std::bit_cast<float>(vertex.bits[3])};
}

void SetBlend(Render::SpriteBatch& sprites, Render::GuiBlend blend)
{
    switch (blend)
    {
    case Render::GuiBlend::AlphaNoTest:
        sprites.SetBlendWithoutAlphaTest();
        return;
    case Render::GuiBlend::Opaque:
        sprites.SetBlend(Render::BlendMode::Opaque);
        return;
    case Render::GuiBlend::Additive:
        sprites.SetBlend(Render::BlendMode::Additive);
        return;
    case Render::GuiBlend::Alpha:
        sprites.SetBlend(Render::BlendMode::Alpha);
        return;
    case Render::GuiBlend::Premultiplied:
        ADD_FAILURE() << "the ported 2D has no premultiplied blend";
        return;
    }
}

bool IsText(const DrawnVertex& vertex)
{
    return vertex.texture.starts_with("text");
}

class FrontEndPixelsTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        const auto data = Tables::LoadGameData(RepoDataDir());
        ASSERT_TRUE(data.HasValue());
        m_data.emplace(std::move(data).Value());
        m_recorded = ReadRecordedCases(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / "quads.txt");
        ASSERT_FALSE(m_recorded.empty());
        m_logins.emplace(RepoDataDir(), ArtEntriesOf(FrontEndScreen::Login));
        m_selections.emplace(RepoDataDir(), ArtEntriesOf(FrontEndScreen::Selection));
        ASSERT_FALSE(HasFailure());
    }

    [[nodiscard]] const BarArt& ArtOfTheGroup(FrontEndScreen group) const
    {
        return group == FrontEndScreen::Login ? *m_logins : *m_selections;
    }

    // The recorded ported quads of `name` at `screen`, the texts left out, on `sprites`.
    void DrawPorted(Render::SpriteBatch& sprites, const BarArt& art, std::string_view name,
                    Core::PixelSize screen) const
    {
        const auto found = std::ranges::find_if(m_recorded, [&](const RecordedCase& one)
                                                { return one.name == name && one.screen == screen; });
        ASSERT_NE(found, m_recorded.end()) << name;
        const std::vector<DrawnVertex>& vertices = found->vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            if (IsText(quad))
                continue;
            std::optional<Render::TextureSlot> slot;
            if (!quad.texture.empty())
            {
                const std::optional<std::uint16_t> slotOfArt = art.SlotOfFile(quad.texture);
                ASSERT_TRUE(slotOfArt.has_value()) << quad.texture;
                slot = Render::TextureSlot{*slotOfArt};
            }
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, slot);
        }
    }

    void ExpectTheSamePixelsOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        std::optional<FrontEndScreen> loaded;
        for (const FrontEndState& state : FrontEndStates())
        {
            if (!IsCompared(state))
                continue;
            if (loaded != state.group)
            {
                ASSERT_TRUE(targets.Load(ArtOfTheGroup(state.group).Loaded()).HasValue());
                loaded = state.group;
            }
            const BarArt& art = ArtOfTheGroup(state.group);
            SCOPED_TRACE(std::string(state.name) + " at " + std::to_string(screen.width));
            DocumentsDrawn documents = DrawnOnTheDocuments(state, screen, *m_data);
            // The documents' texts are not drawn: nothing of them is uploaded either.
            std::erase_if(documents.pieces, [](const GuiPiece& piece)
                          { return piece.command.texture.has_value() && IsGuiText(*piece.command.texture); });
            if (!HasNoArt(state))
            {
                ASSERT_FALSE(documents.pieces.empty());
            }
            ASSERT_TRUE(targets.Load(documents.textures).HasValue());

            const ParityPictures ported = targets.Draw([&](Render::Frame::SceneCanvas& canvas)
                                                       { DrawPorted(canvas.sprites, art, state.name, screen); });
            const ParityPictures drawn =
                targets.Draw([&](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(documents.pieces, canvas); });
            // The art is on both pictures: a black one would be "identical" too (but for the states with no art).
            if (!HasNoArt(state))
            {
                EXPECT_NE(std::ranges::count(ported.openGl, std::uint8_t{0}),
                          static_cast<std::ptrdiff_t>(ported.openGl.size()));
                EXPECT_NE(std::ranges::count(ported.sdlGpu, std::uint8_t{0}),
                          static_cast<std::ptrdiff_t>(ported.sdlGpu.size()));
            }
            EXPECT_EQ(ComparePictures(drawn.openGl, ported.openGl), PictureDifference{}) << "OpenGL";
            EXPECT_EQ(ComparePictures(drawn.sdlGpu, ported.sdlGpu), PictureDifference{}) << "SDL GPU";
        }
        targets.Close();
    }

    TemporaryFolder m_folder{"front-end-pixels"};
    std::optional<Tables::GameData> m_data;
    std::vector<RecordedCase> m_recorded;
    std::optional<BarArt> m_logins;
    std::optional<BarArt> m_selections;
};

TEST_F(FrontEndPixelsTest, TheDocumentsDrawTheFrontEndsArtOfThePortedGameAt1024x768)
{
    ExpectTheSamePixelsOn({1024, 768});
}

TEST_F(FrontEndPixelsTest, TheDocumentsDrawTheFrontEndsArtOfThePortedGameAt1920x1080)
{
    ExpectTheSamePixelsOn({1920, 1080});
}
} // namespace
} // namespace Client::Tests
