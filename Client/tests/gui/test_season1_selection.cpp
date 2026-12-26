#include "Gui/SelectionWindows.h"

#include "Core/PixelSize.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionViews.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "Input/InputState.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "support/BarArt.h"
#include "support/CodedLetters.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingTextDrawer.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"
#include "support/UiInput.h"

#include <glm/ext/vector_float2.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

// A window's boxes are sized by the game: the documents are loaded before it gives them, and no zone is warned about.
TEST_F(Season1SelectionTest, NothingIsLoggedOpeningAndDrawingTheDocuments)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    m_documents->host->Update();

    ExpectTheZonesOn({1024, 768});
    const CanvasTransform on = WindowsOn({1024, 768});
    Render::GuiDrawList list;
    m_windows->bar->Draw(on, list);
    m_windows->create->Draw(on, list);

    Tests::ExpectNoWarning(m_documents->sink);
    m_windows.reset(); // Before the list they drew into goes.
}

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

// Call 3 of the plan, for the selection's two windows: a window opened in a step finds the original's boxes until its
// first draw. The documents were shown on a small screen; the windows reopen on a big one with no draw between, and a
// press on the original's OK or Create there is taken (the last layout's box would not be there).
TEST_F(Season1SelectionTest, AWindowReopenedWithoutADrawUsesItsOriginalBox)
{
    Open({1024, 768});
    ASSERT_FALSE(HasFatalFailure());
    const CanvasTransform small = WindowsOn({1024, 768});
    const CanvasTransform big = WindowsOn({1920, 1080});
    const Ui::TextureSizes sizes = Tests::FakeTextureSizes({});

    FrontEnd::CreateCharacterWindow create(sizes, nullptr);
    create.SetZones(m_windows->create->Zones());
    create.Open();
    Render::SpriteBatch batch;
    Tests::RecordingTextDrawer measure(batch);
    m_windows->create->Show(create.View(measure, small.area), small);
    create.Close();
    create.Open();
    const Ui::Rect ok = FrontEnd::LayoutCreateWindow(big.area, create.ChosenClass()).ok;
    Input::InputState press;
    Tests::ClickAt(press, ok.x + ok.width / 2, ok.y + ok.height / 2);
    EXPECT_EQ(create.Step(press, big.area),
              std::optional<FrontEnd::CreateWindowEvent>{FrontEnd::CreateWindowEvent::Submitted});

    // The bar was shown 100 area pixels to the right of the original's place; reopened, it is where the original has
    // it.
    FrontEnd::SelectionBar bar(sizes, nullptr);
    bar.SetZones(m_windows->bar->Zones());
    bar.Enable(true, false);
    bar.Open();
    const FrontEnd::SelectionBarLayout original = FrontEnd::LayoutSelectionBar(small.area);
    FrontEnd::SelectionBarView shown = ViewAt<FrontEnd::SelectionBarView>(original.bar.x + 100, original.bar.y);
    shown.width = original.bar.width;
    m_windows->bar->Show(shown, small);
    bar.Close();
    bar.Open();
    const Ui::Rect createButton = original.create;
    ASSERT_NE(m_windows->bar->Zones()("create", -1), std::optional<Ui::Rect>{createButton});
    Input::InputState click;
    Tests::ClickAt(click, createButton.x + createButton.width / 2, createButton.y + createButton.height / 2);
    EXPECT_EQ(bar.Step(click, small.area),
              std::optional<FrontEnd::SelectionBarClick>{FrontEnd::SelectionBarClick::Create});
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
                                                           Tests::ShownLettersOf(state.name));
            ++compared;
        }
    }
    EXPECT_GT(compared, 50U);
}

// A draw the projection cut (0x63ca76): the balloons before the cut are whole and the one it stopped at has only its
// box, shown with no texts. The ported drawing drew its box and nothing else; the document draws its three lines as
// empty texts, which show no letter (the scene fails on that frame anyway).
TEST(Season1SelectionBalloonsTest, ACutBalloonDrawsItsBoxAndNoLetters)
{
    for (const PixelSize screen : Screens)
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        Tests::SkinDocuments documents(screen, Tests::CodedLettersFor);
        const std::unique_ptr<SelectionWindows> windows = documents.OpenWindows<SelectionWindows>();
        ASSERT_NE(windows, nullptr);
        const CanvasTransform projected = ScreenLayout::For(screen).Grown(Canvas::Projected);
        FrontEnd::BalloonsView view;
        FrontEnd::BalloonView& whole = view.balloons[0];
        whole.shown = true;
        whole.boxLeft = 10;
        whole.boxTop = 20;
        whole.left = 100;
        whole.top = 50;
        whole.name = "Uno";
        whole.guild = "(G)";
        whole.classAndLevel = "Dark 5";
        FrontEnd::BalloonView& stopped = view.balloons[1];
        stopped.shown = true;
        stopped.boxLeft = 300;
        stopped.boxTop = 40;
        view.cut = "0x63ca76";
        windows->balloons->Show(view, projected);
        documents.list.ClearCommands();
        windows->balloons->Draw(projected, documents.list);

        std::size_t boxes = 0;
        std::vector<std::string> lettersAfterTheCutBox;
        std::string lettersBeforeIt;
        for (const Render::GuiDrawCommand& command : documents.list.Commands())
        {
            if (!command.texture)
                continue;
            if (!Tests::IsGuiText(*command.texture))
            {
                ++boxes;
                continue;
            }
            const auto found = documents.store.Find(*command.texture);
            ASSERT_TRUE(found.has_value());
            const std::string letters = Tests::DecodedText(found->texture, Tests::CodedLetters::LetterWidth);
            if (boxes < 2)
                lettersBeforeIt += letters;
            else
                lettersAfterTheCutBox.push_back(letters);
        }
        EXPECT_EQ(boxes, 2U);
        EXPECT_NE(lettersBeforeIt.find("Uno"), std::string::npos);
        for (const std::string& letters : lettersAfterTheCutBox)
            EXPECT_EQ(letters, "");
    }
}

// Text 1710, which no recorded state shows, goes where the original put it (0x63ec00): at (W - 464, y + 40), the same
// top as the server notice (x + 7, y + 40), whose place the recording does hold. The ornament (W - 189) and this text
// hang from the screen's edge, 22 beyond the bar's right edge, which the document keeps as `width - 442` and
// `width - 167` from the bar's left.
TEST(Season1SelectionBarTest, TheRightTextHangsFromTheScreensEdgeAtTheNoticesTop)
{
    for (const PixelSize screen : Screens)
    {
        SCOPED_TRACE(std::format("{} x {}", screen.width, screen.height));
        Tests::SkinDocuments documents(screen, Tests::CodedLettersFor);
        const std::unique_ptr<SelectionWindows> windows = documents.OpenWindows<SelectionWindows>();
        ASSERT_NE(windows, nullptr);
        const CanvasTransform canvas = WindowsOn(screen);
        const FrontEnd::SelectionBarLayout bar = FrontEnd::LayoutSelectionBar(canvas.area);
        FrontEnd::SelectionBarView view = ViewAt<FrontEnd::SelectionBarView>(bar.bar.x, bar.bar.y);
        view.width = bar.bar.width;
        view.serverNotice = "Aviso";
        view.rightText = "Aviso"; // the same letters: the same offset in their boxes
        windows->bar->Show(view, canvas);
        documents.list.ClearCommands();
        windows->bar->Draw(canvas, documents.list);

        std::optional<glm::vec2> notice, right;
        for (const Render::GuiDrawCommand& command : documents.list.Commands())
        {
            if (!command.texture || !Tests::IsGuiText(*command.texture))
                continue;
            const auto found = documents.store.Find(*command.texture);
            ASSERT_TRUE(found.has_value());
            const std::string letters = Tests::DecodedText(found->texture, Tests::CodedLetters::LetterWidth);
            glm::vec2 corner{1e9f, 1e9f};
            for (const std::uint32_t index : documents.list.Indices(command.mesh))
            {
                const glm::vec2 at = documents.list.Vertices(command.mesh)[index].position + command.translation;
                corner = {std::min(corner.x, at.x), std::min(corner.y, at.y)};
            }
            if (letters != "Aviso")
                continue;
            // The notice is drawn before the right text.
            (notice ? right : notice) = corner;
        }
        ASSERT_TRUE(notice.has_value());
        ASSERT_TRUE(right.has_value());
        EXPECT_EQ(right->y, notice->y);
        // The notice's x is bar.x + 7 and the text's own offset is the same for both.
        const float magnification = canvas.magnification;
        EXPECT_NEAR(right->x - notice->x, static_cast<float>(canvas.area.width - 464 - (bar.bar.x + 7)) * magnification,
                    1.0f); // a text lands on a whole screen pixel
    }
}
} // namespace
} // namespace Client::GameGui
