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
#include "support/ScopedInterfaceScale.h"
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

// The trade and the personal shops drawn by season1's documents are the ported windows, pixel for pixel (the spec's "0
// pixels of difference"): each state's recorded quads (data/shop/comercio/ and tienda-personal/quads.txt) go through
// SpriteBatch on one frame, the document through the GUI on another, over a black world, on OpenGL and on SDL GPU, at
// every screen they were recorded at.
namespace Client::Tests
{
namespace
{
template <typename Document> class SocialPixelsTest : public PortedPixelsTest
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
        const std::filesystem::path folder = RecordedDataDir() / "shop" / Document::Folder;
        this->Load(folder, Document::ArtSlots);
        ASSERT_FALSE(::testing::Test::HasFailure());
        // The recording keeps the cells once: every case whole.
        this->m_ported.clear();
        for (RecordedCase& recorded : Document::Recorded(folder / "quads.txt"))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            this->m_ported.emplace(std::move(key), std::move(recorded));
        }
        ParityTargets targets(screen);
        targets.Open(TinyFonts(this->m_folder.Path()));
        if (::testing::Test::IsSkipped() || ::testing::Test::HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(this->m_art->Loaded()).HasValue());
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        ASSERT_NE(windows, nullptr);
        for (const PieceState& state : Document::States())
        {
            const bool here = state.screen ? *state.screen == screen : AtBothScreens(screen);
            if (!here || !std::string_view(state.name).starts_with(states))
                continue;
            SCOPED_TRACE(std::format("{} at {}", state.name, screen.width));
            ShopScene scene(this->m_data, screen);
            const auto view = Document::ViewOf(scene, state);
            if (!view.has_value())
                continue;
            const ScopedInterfaceScale scale(state.interfacePercent);
            documents.host->Resize(screen);
            // The canvas follows the interface's size.
            const Render::CanvasTransform right = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
            Document::GiveTheArt(scene, documents);
            KeepTheMarks(documents);
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            m_marked += DrawsAMark(key) ? 1U : 0U;
            this->ExpectTheSameFrames(targets, documents, key,
                                      [&]
                                      {
                                          static_cast<void>(windows->Show(*view, right));
                                          windows->Draw(right, documents.list);
                                      });
            ++drawn;
        }
        targets.Close();
    }

    static bool AtBothScreens(Core::PixelSize screen)
    {
        return screen == Core::PixelSize{1024, 768} || screen == Core::PixelSize{1920, 1080};
    }

    // Whether the ported window's recorded quads hold a mark the game painted.
    bool DrawsAMark(const std::string& key) const
    {
        const auto ported = this->m_ported.find(key);
        return ported != this->m_ported.end() &&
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

using TradePixelsTest = SocialPixelsTest<TradeDocument>;
using PersonalShopPixelsTest = SocialPixelsTest<PersonalShopDocument>;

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

TEST_F(PersonalShopPixelsTest, ThePersonalShopDocumentDrawsThePortedWindowAt1024x768)
{
    const std::size_t drawn = ExpectTheSamePixelsOn({1024, 768});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 15U);
    }
}

TEST_F(PersonalShopPixelsTest, ThePersonalShopDocumentDrawsThePortedWindowAt1920x1080)
{
    const std::size_t drawn = ExpectTheSamePixelsOn({1920, 1080});
    if (!IsSkipped())
    {
        EXPECT_GT(drawn, 15U);
    }
}

TEST_F(PersonalShopPixelsTest, TheStatesOfTheirOwnScreenDrawTheSamePixels)
{
    const std::size_t small = ExpectTheSamePixelsOn({800, 600});
    if (IsSkipped())
        return;
    EXPECT_EQ(small, 2U);
    EXPECT_EQ(ExpectTheSamePixelsOn({2560, 1440}), 4U);
}
} // namespace
} // namespace Client::Tests
