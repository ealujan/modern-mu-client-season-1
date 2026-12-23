#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/HudNoticeDocuments.h"
#include "support/HudNoticeScenes.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/PortedSlides.h"
#include "Ui/SlidesView.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The status icons, the hero's warnings, the macro time and the slide banner drawn by season1's documents are the
// ported ones, pixel for pixel (the spec's "0 pixels of difference"): each recorded state's quads
// (data/hud-notices/quads.txt, as the batch held them) go through SpriteBatch on one frame, the documents (shown by the
// HUD's own frame) through the GUI on another, over a black world, on OpenGL and on SDL GPU, at both sizes. A status
// help's box is ported code still, so its states compare the icons alone.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};

std::filesystem::path PortedData()
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "hud-notices" / "quads.txt";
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

class HudNoticePixelsTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, HudNoticeArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : ReadRecordedCases(PortedData()))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The recorded quads of the case `key`, on `sprites`; each text in the slot `texts` has for its name.
    void DrawPorted(Render::SpriteBatch& sprites, const RecordedCase& ported,
                    const std::map<std::string, Render::TextureSlot>& texts) const
    {
        const std::vector<DrawnVertex>& vertices = ported.vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, SlotOf(quad.texture, texts));
        }
    }

    std::optional<Render::TextureSlot> SlotOf(const std::string& name,
                                              const std::map<std::string, Render::TextureSlot>& texts) const
    {
        if (name.empty())
            return std::nullopt;
        const auto text = texts.find(name);
        if (text != texts.end())
            return text->second;
        const std::optional<std::uint16_t> art = m_art->SlotOfFile(name);
        EXPECT_TRUE(art.has_value()) << name;
        return Render::TextureSlot{art.value_or(0)};
    }

    // Both backends draw the ported quads and the documents of each state of `layers`, and each draws the two alike:
    // not a pixel apart.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, std::initializer_list<HudLayer> layers)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        HudNoticeDocuments notices(screen);
        ASSERT_TRUE(notices.Opened());
        std::size_t drawn = 0;
        for (const HudState& state : HudNoticeStates())
        {
            if (std::ranges::find(layers, state.layer) == layers.end())
                continue;
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ExpectTheSameFrames(targets, notices, state, drawn);
        }
        // Not vacuous.
        EXPECT_GT(drawn, 0U);
        targets.Close();
    }

    void ExpectTheSameFrames(ParityTargets& targets, HudNoticeDocuments& notices, const HudState& state,
                             std::size_t& drawn)
    {
        const Core::PixelSize screen = notices.documents.screenOf;
        std::string name = state.name;
        if (state.layer == HudLayer::StatusHelp)
            name = state.percent == 100 ? "icons-all" : "icons-all-75";
        const auto ported = m_ported.find(std::format("{}x{} {}", screen.width, screen.height, name));
        ASSERT_NE(ported, m_ported.end());
        ExpectTheSameAs(targets, notices, state, ported->second, drawn);
    }

    void ExpectTheSameAs(ParityTargets& targets, HudNoticeDocuments& notices, const HudState& state,
                         const RecordedCase& ported, std::size_t& drawn)
    {
        const Core::PixelSize screen = notices.documents.screenOf;
        static_cast<void>(DrawnHudState(state, screen, m_data,
                                        [this, &notices](HudScene& scene) { notices.Install(scene, *m_art); }));
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(notices.documents, notices.pieces, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(notices.documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        ASSERT_TRUE(targets.Load(textures).HasValue());

        const ParityPictures drawnPorted =
            targets.Draw([&](Render::Frame::SceneCanvas& canvas) { DrawPorted(canvas.sprites, ported, texts); });
        const ParityPictures documents = targets.Draw([&notices](Render::Frame::SceneCanvas& canvas)
                                                      { DrawAtTheGuisPoint(notices.pieces, canvas); });
        if (!ported.vertices.empty())
        {
            ++drawn;
            // The piece is on both pictures: a black one would be "identical" too.
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
        }
        EXPECT_EQ(ComparePictures(documents.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(documents.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    // The long banners have no recorded quads: the ported drawing (support/PortedSlides) makes them, and its texts
    // are named by their pixels like the documents'.
    void ExpectTheSameLongBannersOn(Core::PixelSize screen)
    {
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        HudNoticeDocuments notices(screen);
        ASSERT_TRUE(notices.Opened());
        std::size_t drawn = 0;
        for (const HudState& state : LongBannerStates())
        {
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            const DrawnHud ported = DrawnHudState(
                state, screen, m_data, [](HudScene& scene)
                { scene.slides.show = [&scene](const Ui::SlidesView& view) { DrawThePortedSlides(view, scene); }; });
            ExpectTheSameAs(targets, notices, state, ported.drawn, drawn);
        }
        EXPECT_EQ(drawn, LongBannerStates().size());
        targets.Close();
    }

    // The texts the layer drew, each as a texture of the ported side under its name, in the game's text slots.
    void KeepTheTexts(const SkinDocuments& documents, const std::vector<GuiPiece>& pieces,
                      std::map<std::string, Render::TextureSlot>& texts,
                      std::vector<Data::Textures::LoadedTexture>& textures) const
    {
        for (const GuiPiece& piece : pieces)
        {
            const Render::GuiDrawCommand& command = piece.command;
            if (!command.texture.has_value() || !IsGuiText(*command.texture))
                continue;
            const std::string name = TextNamed(documents.store, *command.texture);
            if (texts.contains(name))
                continue;
            Data::Textures::LoadedTexture text = *documents.store.Find(*command.texture);
            const Render::TextureSlot slot{
                static_cast<std::uint16_t>(Render::FirstTextTextureSlot.value + texts.size())};
            text.slot = slot.value;
            texts.emplace(name, slot);
            textures.push_back(std::move(text));
        }
    }

    TemporaryFolder m_folder{"hud-notice-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

TEST_F(HudNoticePixelsTest, EveryIconStateIsTheArtPixelForPixelAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, {HudLayer::Icons, HudLayer::StatusHelp});
}

TEST_F(HudNoticePixelsTest, EveryIconStateIsTheArtPixelForPixelAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, {HudLayer::Icons, HudLayer::StatusHelp});
}

TEST_F(HudNoticePixelsTest, EveryWarningStateIsTheArtPixelForPixelAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, {HudLayer::Warnings, HudLayer::Macro});
}

TEST_F(HudNoticePixelsTest, EveryWarningStateIsTheArtPixelForPixelAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, {HudLayer::Warnings, HudLayer::Macro});
}

TEST_F(HudNoticePixelsTest, EveryBannerStateIsTheArtPixelForPixelAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, {HudLayer::Banner});
}

TEST_F(HudNoticePixelsTest, EveryBannerStateIsTheArtPixelForPixelAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, {HudLayer::Banner});
}

TEST_F(HudNoticePixelsTest, ALongBannerIsTheArtPixelForPixelAt1024x768)
{
    ExpectTheSameLongBannersOn(Xga);
}

TEST_F(HudNoticePixelsTest, ALongBannerIsTheArtPixelForPixelAt1920x1080)
{
    ExpectTheSameLongBannersOn(FullHd);
}
} // namespace
} // namespace Client::Tests
