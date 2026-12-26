#include "Core/PixelSize.h"
#include "Kernel/GuildDirectory.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Guild/GuildMarks.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/NpcWindowDocuments.h"
#include "support/ParityPictures.h"
#include "support/PortedPixels.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <utility>

// The trade drawn by season1's document is the ported window, pixel for pixel (the spec's "0 pixels of difference"):
// each state's recorded quads (data/shop/comercio/quads.txt) go through SpriteBatch on one frame, the document through
// the GUI on another, over a black world, on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
class TradePixelsTest : public PortedPixelsTest
{
protected:
    // The states whose name starts with `states`; returns how many were drawn.
    std::size_t ExpectTheSamePixelsOn(Core::PixelSize screen, std::string_view states = "")
    {
        std::size_t drawn = 0;
        ExpectThePixelsOfTheStates(screen, states, drawn);
        return drawn;
    }

    std::size_t m_marked = 0;

private:
    void ExpectThePixelsOfTheStates(Core::PixelSize screen, std::string_view states, std::size_t& drawn)
    {
        const std::filesystem::path folder = RecordedDataDir() / "shop" / TradeDocument::Folder;
        Load(folder, TradeDocument::ArtSlots);
        ASSERT_FALSE(HasFailure());
        // The recording keeps the cells once: every case whole.
        m_ported.clear();
        for (RecordedCase& recorded : TradeDocument::Recorded(folder / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<TradeDocument::Windows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
        for (const PieceState& state : TradeDocument::States())
        {
            if (!std::string_view(state.name).starts_with(states))
                continue;
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(m_data, screen);
            const auto view = TradeDocument::ViewOf(scene, state);
            if (!view.has_value())
                continue;
            TradeDocument::GiveTheArt(scene, documents);
            KeepTheMarks(documents);
            m_marked += DrawsAMark(std::format("{}x{} {}", screen.width, screen.height, state.name)) ? 1U : 0U;
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            ExpectTheSameFrames(targets, documents, key,
                                [&]
                                {
                                    static_cast<void>(windows->Show(*view, right));
                                    windows->Draw(right, documents.list);
                                });
            ++drawn;
        }
        targets.Close();
    }

    // Whether the ported window's recorded quads hold a mark the game painted.
    bool DrawsAMark(const std::string& key) const
    {
        const auto ported = m_ported.find(key);
        return ported != m_ported.end() &&
               std::ranges::any_of(ported->second.vertices,
                                   [this](const DrawnVertex& vertex) { return m_painted.contains(vertex.texture); });
    }

    void KeepTheMarks(const SkinDocuments& documents)
    {
        m_painted.clear();
        for (std::size_t index = 0; index < Kernel::GuildTableSize; ++index)
        {
            const auto slot = Guild::GuildMarkTextures::SlotOf(static_cast<std::int32_t>(index), false);
            if (documents.store.Find(slot))
                m_painted.emplace("mark " + TextNamed(documents.store, slot), slot);
        }
    }
};

TEST_F(TradePixelsTest, TheTradeDocumentDrawsThePortedTradeAt1024x768)
{
    const std::size_t drawn = ExpectTheSamePixelsOn({1024, 768});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 30U);
    }
}

TEST_F(TradePixelsTest, TheTradeDocumentDrawsThePortedTradeAt1920x1080)
{
    const std::size_t drawn = ExpectTheSamePixelsOn({1920, 1080});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 30U);
    }
}

TEST_F(TradePixelsTest, TheOthersMarkIsTheGamesTexture)
{
    const std::size_t drawn = ExpectTheSamePixelsOn({1024, 768}, "comercio-gremio");
    if (IsSkipped())
        return;
    EXPECT_GT(drawn, 0U);
    // The ported window drew the mark from the game's own texture, and so does the document (the pixels above).
    EXPECT_GT(m_marked, 0U);
}
} // namespace
} // namespace Client::Tests
