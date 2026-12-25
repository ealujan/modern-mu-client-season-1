#pragma once

#include "Core/PixelSize.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopNpcScenes.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

// A season1 document of an NPC's window against the ported window (shop Task 7): shown the view of each recorded state
// and drawn, it gives the quads the ported window gave (data/shop/<window>/quads.txt, recorded before the drawing was
// deleted). `Document` is one of support/NpcWindowDocuments.h.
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
        m_art.emplace(m_dataRoot, ShopArtSlots);
        ASSERT_FALSE(HasFailure());
        const std::filesystem::path quads =
            std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "shop" / Document::Folder / "quads.txt";
        for (RecordedCase& recorded : NpcDrawingsOf(quads))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    void ExpectThePortedWindowOn(Core::PixelSize screen)
    {
        SkinDocuments documents(screen);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        ASSERT_NE(windows, nullptr);
        const Render::CanvasTransform right = RightOf(screen);
        for (const PieceState& state : NpcWindowStates(Document::Piece))
        {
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
            static_cast<void>(windows->Show(*view, right));
            documents.list.ClearCommands();
            windows->Draw(right, documents.list);
            ExpectTheSameVertices(GuiVertices(documents.list, documents.store, *m_art), ported->second.vertices);
        }
        ExpectNoWarning(documents.sink);
    }

    // The view of the state named after the window itself.
    typename Document::View TheOpenWindow()
    {
        for (const PieceState& state : NpcWindowStates(Document::Piece))
        {
            if (state.name != Document::Folder)
                continue;
            ShopScene scene(m_data, FullHdScreen);
            return Document::ViewOf(scene, state).value_or(typename Document::View{});
        }
        ADD_FAILURE() << "no " << Document::Folder;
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
            EXPECT_EQ(windows->Show(view, RightOf(screen)), original);
            documents.host->Resize(Hd900Screen);
            EXPECT_EQ(windows->Show(view, RightOf(Hd900Screen)), original);
            const ScopedInterfaceScale larger(150);
            documents.host->Resize(FullHdScreen);
            EXPECT_EQ(windows->Show(view, RightOf(FullHdScreen)), original);
            ExpectNoWarning(documents.sink);
        }
    }

    // The layout the document `name`.rcss gives with `rule` appended to it.
    typename Document::Layout LayoutWith(const std::string& name, std::string rule)
    {
        GuiSkins skins;
        skins.Append(name + ".rcss", std::move(rule));
        SkinDocuments documents(FullHdScreen, SkinDocuments::FakeLetters, &skins);
        const auto windows = documents.OpenWindows<typename Document::Windows>();
        EXPECT_NE(windows, nullptr);
        if (windows == nullptr)
            return {};
        return windows->Show(TheOpenWindow(), RightOf(FullHdScreen));
    }

    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};
} // namespace Client::Tests
