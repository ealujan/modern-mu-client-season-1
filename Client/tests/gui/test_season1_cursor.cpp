#include "Input/Key.h"
#include "Render/GuiDrawList.h"
#include "Core/PixelSize.h"
#include "Assets/TextureSets.h"
#include "Data/Textures/Sampling.h"
#include "Hud/MapBannerView.h"
#include "Ui/CursorView.h"
#include "Gui/CursorWindow.h"
#include "support/CursorDocuments.h"
#include "support/CursorScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <algorithm>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's cursor and map banner against the ported drawing (over the world Task 7): each recorded state's view, drawn
// by its document, gives the quads the game drew with it, as recorded before the drawing was deleted (data/cursor/ and
// data/map-banner/).
namespace Client::GameGui
{
namespace
{
using Tests::CursorDocuments;
using Tests::CursorScreens;
using Tests::CursorState;
using Tests::DrawnVertex;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga = CursorScreens[0];
constexpr Core::PixelSize FullHd = CursorScreens[1];

std::string Key(Core::PixelSize screen, std::string_view name)
{
    return std::format("{}x{} {}", screen.width, screen.height, name);
}

class Season1CursorTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        for (const auto& [family, file] : {std::pair{"cursor", "quads-1024.txt"}, std::pair{"cursor", "quads-1920.txt"},
                                           std::pair{"map-banner", "quads.txt"}})
        {
            for (RecordedCase& recorded : Tests::ReadRecordedCases(Tests::RecordedDataDir() / family / file))
            {
                std::string key = Key(recorded.screen, recorded.name);
                m_quads.emplace(std::move(key), std::move(recorded));
            }
        }
        ASSERT_FALSE(m_quads.empty());
    }

    [[nodiscard]] const std::vector<DrawnVertex>& Recorded(Core::PixelSize screen, std::string_view name) const
    {
        static const std::vector<DrawnVertex> Missing;
        const auto found = m_quads.find(Key(screen, name));
        EXPECT_NE(found, m_quads.end()) << Key(screen, name);
        return found == m_quads.end() ? Missing : found->second.vertices;
    }

    // The view the game shows its cursor's document in the state.
    static Ui::CursorView ViewOf(std::string_view state, Core::PixelSize screen)
    {
        for (const CursorState& one : Tests::CursorStates())
        {
            if (one.name == state)
                return Tests::DrawnCursorState(one, screen).view.value_or(Ui::CursorView{});
        }
        ADD_FAILURE() << "no state " << state;
        return {};
    }

    std::map<std::string, RecordedCase> m_quads;
};

class Season1CursorScreenTest : public Season1CursorTest, public ::testing::WithParamInterface<Core::PixelSize>
{
};

TEST_P(Season1CursorScreenTest, EachStateDrawsAsThePortedCursor)
{
    const Core::PixelSize screen = GetParam();
    // The scenes have their own host, and the process has one.
    std::vector<std::pair<std::string_view, Ui::CursorView>> views;
    for (const CursorState& state : Tests::CursorStates())
        views.emplace_back(state.name, Tests::DrawnCursorState(state, screen).view.value_or(Ui::CursorView{}));

    CursorDocuments documents(screen);
    ASSERT_NE(documents.cursor, nullptr);
    for (const auto& [state, view] : views)
    {
        SCOPED_TRACE(state);
        Tests::ExpectTheSameVertices(documents.Draw(view, screen), Recorded(screen, std::format("{}/cursor-1", state)));
    }
    Tests::ExpectNoWarning(documents.skinned.sink);
}

TEST_P(Season1CursorScreenTest, EachBannerDrawsAsThePortedOne)
{
    const Core::PixelSize screen = GetParam();
    std::vector<std::pair<std::string_view, Hud::MapBannerView>> views;
    for (const CursorState& state : Tests::BannerStates())
    {
        const Tests::DrawnFrame drawn = Tests::DrawnBannerState(state, screen);
        if (drawn.banner.has_value())
            views.emplace_back(state.name, *drawn.banner);
    }
    ASSERT_EQ(views.size(), Tests::BannerStates().size() - 1) << "all but the one whose image is not there";

    CursorDocuments documents(screen);
    ASSERT_NE(documents.banner, nullptr);
    for (const auto& [state, view] : views)
    {
        SCOPED_TRACE(state);
        Tests::ExpectTheSameVertices(documents.Draw(view, screen), Recorded(screen, std::format("{}/cartel", state)));
    }
    Tests::ExpectNoWarning(documents.skinned.sink);
}

INSTANTIATE_TEST_SUITE_P(Screens, Season1CursorScreenTest, ::testing::ValuesIn(CursorScreens),
                         [](const ::testing::TestParamInfo<Core::PixelSize>& screen)
                         { return std::format("At{}", screen.param.width); });

// The sampling the store holds for what each command of the list draws.
void ExpectTheSampling(const CursorDocuments& documents, Data::Textures::Sampling expected, std::string_view what)
{
    ASSERT_FALSE(documents.skinned.list.Commands().empty()) << what;
    for (const Render::GuiDrawCommand& command : documents.skinned.list.Commands())
    {
        ASSERT_TRUE(command.texture.has_value()) << what;
        const auto uploaded = documents.skinned.store.Find(*command.texture);
        ASSERT_TRUE(uploaded.has_value()) << what;
        EXPECT_EQ(uploaded->sampling.filter, expected.filter) << what;
        EXPECT_EQ(uploaded->sampling.wrap, expected.wrap) << what;
    }
}

// 0x61ccb0 loads Cursor to CursorDontMove linear, and CursorID and CursorAttack2 nearest.
TEST_F(Season1CursorTest, EveryCursorSamplesAsItsSlot)
{
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.cursor, nullptr);
    using Data::Textures::Filter;
    using Data::Textures::Wrap;
    for (std::size_t index = 0; index <= static_cast<std::size_t>(Ui::CursorKind::RepairUpright); ++index)
    {
        const auto kind = static_cast<Ui::CursorKind>(index);
        documents.Draw(Ui::CursorView{.kind = kind, .left = 100.0f, .top = 100.0f, .width = 24.0f}, Xga);
        const bool nearest = kind == Ui::CursorKind::Commands || kind == Ui::CursorKind::SiegeAttack;
        ExpectTheSampling(documents, {.filter = nearest ? Filter::Nearest : Filter::Linear, .wrap = Wrap::Clamp},
                          KindOf(kind));
    }
}

// 0x63bd00(image, 0x66a, GL_NEAREST, GL_CLAMP, 0, 1), for every map's image.
TEST_F(Season1CursorTest, EveryBannerSamplesAsItsUpload)
{
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.banner, nullptr);
    for (const auto& entry : Assets::MapBannerTextureSet)
    {
        std::string path(entry.path);
        std::ranges::replace(path, '\\', '/');
        const Hud::MapBannerView view{.shown = true, .image = "Data/" + path, .name = "", .opacity = 1.0f};
        documents.Draw(view, Xga);
        ExpectTheSampling(documents, {.filter = Data::Textures::Filter::Nearest, .wrap = Data::Textures::Wrap::Clamp},
                          path);
    }
    Tests::ExpectNoWarning(documents.skinned.sink);
}

TEST_F(Season1CursorTest, AResizeBetweenTwoFramesPlacesItAgain)
{
    const Ui::CursorView small = ViewOf("normal", Xga);
    const Ui::CursorView wide = ViewOf("normal", FullHd);
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.cursor, nullptr);
    Tests::ExpectTheSameVertices(documents.Draw(small, Xga), Recorded(Xga, "normal/cursor-1"));

    Tests::ExpectTheSameVertices(documents.Draw(wide, FullHd), Recorded(FullHd, "normal/cursor-1"));
}

TEST_F(Season1CursorTest, ASkinWithABrokenCursorGetsSeason1s)
{
    const Ui::CursorView view = ViewOf("normal", Xga);
    const Tests::GuiSkins skins;
    CursorDocuments documents(Xga, &skins, "rota");
    ASSERT_NE(documents.cursor, nullptr);

    Tests::ExpectTheSameVertices(documents.Draw(view, Xga), Recorded(Xga, "normal/cursor-1"));
}

// The cursor's window is the last drawn in every frame of the login, the selection and the game.
TEST_F(Season1CursorTest, TheSkinToolsDebuggerDoesNotShowOnTheCursor)
{
    const Ui::CursorView view = ViewOf("normal", Xga);
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.cursor, nullptr);
    documents.Draw(Hud::MapBannerView{}, Xga);
    documents.Draw(view, Xga);

    ASSERT_TRUE(documents.skinned.host->ToggleDebugger());

    Tests::ExpectTheSameVertices(documents.Draw(view, Xga), Recorded(Xga, "normal/cursor-1"));
}

// A map whose first image could not be read: the banner fades with no image.
TEST_F(Season1CursorTest, ABannerThatIsOnWithoutAnImageDrawsNothing)
{
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.banner, nullptr);

    EXPECT_TRUE(
        documents.Draw(Hud::MapBannerView{.shown = true, .image = "", .name = "", .opacity = 1.0f}, Xga).empty());
    Tests::ExpectNoWarning(documents.skinned.sink);
}

// Every window the client opens over the game passes the presses through: the cursor, always under the mouse, too.
TEST_F(Season1CursorTest, APressOnTheCursorIsNotTaken)
{
    CursorDocuments documents(Xga);
    ASSERT_NE(documents.cursor, nullptr);
    documents.Draw(Ui::CursorView{.left = 100.0f, .top = 100.0f, .width = 24.0f}, Xga);

    EXPECT_FALSE(documents.skinned.host->MouseMove({176.0f, 176.0f}));
    EXPECT_FALSE(documents.skinned.host->MouseButton(Input::MouseButton::Left, true));
}
} // namespace
} // namespace Client::GameGui
