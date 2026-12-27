#pragma once

#include "Core/PixelSize.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/DocumentSpace.h"
#include "support/FontRecord.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>

// A season1 document of an NPC's window or the trade's against the ported window (shop Tasks 7 and 10): shown the view
// of each recorded state and drawn, it gives the quads the ported window gave (data/shop/<window>/quads.txt, recorded
// before the drawing was deleted). `Document` is one of support/NpcWindowDocuments.h.
namespace Client::Tests
{
inline constexpr Core::PixelSize XgaScreen{1024, 768};
inline constexpr Core::PixelSize FullHdScreen{1920, 1080};
inline constexpr Core::PixelSize Hd900Screen{1600, 900};

inline Render::CanvasTransform RightOf(Core::PixelSize screen)
{
    return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
}

template <typename Document> class NpcWindowDocumentTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Document::ArtSlots);
        ASSERT_FALSE(HasFailure());
        const std::filesystem::path quads = RecordedDataDir() / "shop" / Document::Folder / "quads.txt";
        for (RecordedCase& recorded : Document::Recorded(quads))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The states recorded at `screen`: each at both screens, or at the one it names, with its interface size.
    void ExpectThePortedWindowOn(Core::PixelSize screen)
    {
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        ASSERT_NE(windows, nullptr);
        std::size_t drawn = 0;
        for (const PieceState& state : Document::States())
        {
            const bool here = state.screen ? *state.screen == screen : screen == XgaScreen || screen == FullHdScreen;
            if (!here)
                continue;
            const std::string key = std::format("{}x{} {}", screen.width, screen.height, state.name);
            SCOPED_TRACE(key);
            ShopScene scene(m_data, screen);
            const auto view = Document::ViewOf(scene, state);
            const auto ported = m_ported.find(key);
            ASSERT_NE(ported, m_ported.end());
            // A closed window hands no view: the ported one drew nothing.
            ASSERT_EQ(view.has_value(), !ported->second.vertices.empty());
            if (!view.has_value())
                continue;
            const ScopedInterfaceScale scale(state.interfacePercent);
            documents.host->Resize(screen);
            // The canvas follows the interface's size.
            const Render::CanvasTransform right = SpaceOf<Document>(screen);
            Document::GiveTheArt(scene, documents);
            static_cast<void>(windows->Show(*view, right));
            documents.list.ClearCommands();
            windows->Draw(right, documents.list);
            ExpectTheSameVertices(Document::Vertices(documents, *m_art), ported->second.vertices);
            ++drawn;
        }
        EXPECT_GT(drawn, 0u);
        ExpectNoWarning(documents.sink);
    }

    // The view of the state that shows the window as it opens.
    typename Document::View TheOpenWindow()
    {
        for (const PieceState& state : Document::States())
        {
            if (state.name != Document::OpenState)
                continue;
            ShopScene scene(m_data, FullHdScreen);
            return Document::ViewOf(scene, state).value_or(typename Document::View{});
        }
        ADD_FAILURE() << "no " << Document::OpenState;
        return {};
    }

    void ExpectTheOriginalsLayout()
    {
        const auto view = TheOpenWindow();
        const typename Document::Layout original{};
        for (const Core::PixelSize screen : {XgaScreen, FullHdScreen})
        {
            SCOPED_TRACE(screen.width);
            SkinDocuments documents(screen);
            const auto windows = documents.OpenWindows<typename Document::Windows>();
            ASSERT_NE(windows, nullptr);
            EXPECT_EQ(windows->Show(view, SpaceOf<Document>(screen)), original);
            documents.host->Resize(Hd900Screen);
            EXPECT_EQ(windows->Show(view, SpaceOf<Document>(Hd900Screen)), original);
            const ScopedInterfaceScale larger(150);
            documents.host->Resize(FullHdScreen);
            EXPECT_EQ(windows->Show(view, SpaceOf<Document>(FullHdScreen)), original);
            ExpectNoWarning(documents.sink);
        }
    }

    // The layout the document gives with `rule` appended to its style sheet.
    typename Document::Layout LayoutWith(std::string rule)
    {
        GuiSkins skins;
        skins.Append(std::string(Document::Folder) + ".rcss", std::move(rule));
        SkinDocuments documents(FullHdScreen, SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        EXPECT_NE(windows, nullptr);
        if (windows == nullptr)
            return {};
        return windows->Show(TheOpenWindow(), SpaceOf<Document>(FullHdScreen));
    }

    // Where a rule that moves every zone three units right and down puts one: the window's box by three, and the
    // others, which count from its corner, by three more from it. A zone the document lacks keeps the original's box.
    static Kernel::LayoutBox Moved(Kernel::LayoutBox box)
    {
        box.left += 3;
        box.top += 3;
        return box;
    }

    // Each text the document draws showing `view`, as "font: text". The texts of `view` differ from each other.
    std::set<std::string> FontsOf(const typename Document::View& view)
    {
        FontRecord fonts;
        SkinDocuments documents(XgaScreen, fonts.Letters());
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        EXPECT_NE(windows, nullptr);
        if (windows == nullptr)
            return {};
        static_cast<void>(windows->Show(view, SpaceOf<Document>(XgaScreen)));
        windows->Draw(SpaceOf<Document>(XgaScreen), documents.list);
        ExpectNoWarning(documents.sink);
        return fonts.Drawn();
    }

    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};
} // namespace Client::Tests
