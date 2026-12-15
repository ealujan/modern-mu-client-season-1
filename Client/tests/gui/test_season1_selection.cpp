#include "Gui/SelectionWindows.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/EscapeWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// season1's selection documents (front end Task 6): they draw each window as the ported drawing did (the recorded
// quads, data/front-end/quads.txt), and their zones are the original's boxes, at both sizes, after a resize and at 150
// percent.
namespace Client::GameGui
{
namespace
{
using Core::PixelSize;
using Render::Canvas;
using Render::CanvasTransform;
using Render::ScreenLayout;

constexpr std::array<PixelSize, 2> Screens{{{1024, 768}, {1920, 1080}}};

// The windows' canvas (the scene's, grown), whose area they lay out on.
CanvasTransform WindowsOn(PixelSize screen)
{
    return ScreenLayout::For(screen).Grown(Canvas::Scene);
}

// A view with only its place: the other fields stay as a new window has them.
template <typename View> View ViewAt(int left, int top)
{
    View view{};
    view.left = left;
    view.top = top;
    return view;
}

class Season1SelectionTest : public ::testing::Test
{
protected:
    void Open(PixelSize screen)
    {
        m_windows.reset(); // before the host they close in
        m_documents.emplace(screen);
        m_windows = m_documents->OpenWindows<SelectionWindows>();
        ASSERT_NE(m_windows, nullptr);
    }

    static void ExpectRect(const std::optional<Ui::Rect>& zone, const Ui::Rect& original, std::string_view what)
    {
        ASSERT_TRUE(zone.has_value()) << what;
        EXPECT_EQ(*zone, original) << what << ": (" << zone->x << ", " << zone->y << ", " << zone->width << ", "
                                   << zone->height << ") against (" << original.x << ", " << original.y << ", "
                                   << original.width << ", " << original.height << ")";
    }

    // The bar's and the create window's zones at `screen` against the original's boxes (the Dark Lord's window too: its
    // attributes' box is taller).
    void ExpectTheZonesOn(PixelSize screen)
    {
        const CanvasTransform windows = WindowsOn(screen);
        const PixelSize area = windows.area;
        SCOPED_TRACE(std::format("{} x {}, area {} x {}", screen.width, screen.height, area.width, area.height));

        const FrontEnd::SelectionBarLayout bar = FrontEnd::LayoutSelectionBar(area);
        FrontEnd::SelectionBarView barView = ViewAt<FrontEnd::SelectionBarView>(bar.bar.x, bar.bar.y);
        barView.width = bar.bar.width;
        m_windows->bar->Show(barView, windows);
        const Ui::WindowZones barZones = m_windows->bar->Zones();
        ExpectRect(barZones("bar", -1), bar.bar, "bar");
        ExpectRect(barZones("create", -1), bar.create, "bar create");
        ExpectRect(barZones("menu", -1), bar.menu, "bar menu");
        ExpectRect(barZones("connect", -1), bar.connect, "bar connect");
        ExpectRect(barZones("delete", -1), bar.remove, "bar delete");

        for (const std::uint8_t characterClass : {std::uint8_t{1}, std::uint8_t{4}})
        {
            const FrontEnd::CreateWindowLayout create = FrontEnd::LayoutCreateWindow(area, characterClass);
            FrontEnd::CreateView createView = ViewAt<FrontEnd::CreateView>(create.box.x, create.box.y);
            createView.attributesHeight = create.attributes.height;
            m_windows->create->Show(createView, windows);
            const Ui::WindowZones zones = m_windows->create->Zones();
            const std::string what = std::format("create window of class {}", characterClass);
            for (std::size_t index = 0; index < FrontEnd::CreatableClassCount; ++index)
                ExpectRect(zones("class", static_cast<int>(index)), create.classes[index],
                           std::format("{} class {}", what, index));
            ExpectRect(zones("ok", -1), create.ok, what + " ok");
            ExpectRect(zones("cancel", -1), create.cancel, what + " cancel");
            // The preview's view stands at the box's corner, 410 x 335.
            ExpectRect(zones("vista", -1),
                       Ui::Rect{.x = create.box.x,
                                .y = create.box.y,
                                .width = FrontEnd::CreatePreviewWidth,
                                .height = FrontEnd::CreatePreviewHeight},
                       what + " preview");
        }
    }

    // The windows close in the host: they go first.
    std::optional<Tests::SkinDocuments> m_documents;
    std::unique_ptr<SelectionWindows> m_windows;

    void TearDown() override
    {
        m_windows.reset();
    }
};

// The zones of the selection's documents are the original's boxes, at both sizes, after a resize and with the
// interface at 150 percent (what the documents lay out on follows the area).
TEST_F(Season1SelectionTest, TheDocumentsZonesAreTheOriginalBoxes)
{
    for (const PixelSize screen : Screens)
    {
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        ExpectTheZonesOn(screen);
    }
}

TEST_F(Season1SelectionTest, TheZonesFollowAResize)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    ExpectTheZonesOn({1024, 768});
    m_documents->host->Resize({1600, 900});
    ExpectTheZonesOn({1600, 900});
}

TEST_F(Season1SelectionTest, TheZonesFollowTheInterfaceSize)
{
    const Tests::ScopedInterfaceScale bigger(150);
    for (const PixelSize screen : Screens)
    {
        Open(screen);
        ASSERT_FALSE(HasFatalFailure());
        ExpectTheZonesOn(screen);
    }
}

// Every selection state of the recording (data/front-end/quads.txt), at both sizes, drawn by the documents from the
// windows' views: the quads the ported windows drew, with their art, colors and blends. A text is the letters its box
// shows. The scene's frames replay in test_front_end_scenes.
TEST(Season1SelectionParityTest, EachSelectionDocumentDrawsAsThePortedWindow)
{
    const Tables::GameData data = Tables::LoadGameData(Tests::RepoDataDir()).Value();
    const std::filesystem::path quadsFile = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / "quads.txt";
    const std::vector<Tests::RecordedCase> recorded = Tests::ReadRecordedCases(quadsFile);
    std::size_t compared = 0;
    for (const PixelSize screen : Tests::FrontEndScreens)
    {
        for (const Tests::FrontEndState& state : Tests::FrontEndStates())
        {
            if (state.group != Tests::FrontEndScreen::Selection)
                continue;
            const auto found = std::ranges::find_if(recorded, [&](const Tests::RecordedCase& one)
                                                    { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(found, recorded.end()) << state.name;
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const Tests::RecordedCase drawn = Tests::DrawnState(state, screen, data);
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(drawn.vertices, found->vertices,
                                                           Tests::ShownLetters::Anywhere);
            ++compared;
        }
    }
    EXPECT_GT(compared, 50U);
}
} // namespace
} // namespace Client::GameGui
