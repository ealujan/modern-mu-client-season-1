#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/MapBanner.h"
#include "Hud/MapBannerView.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/ReferenceScreen.h"
#include "Gui/CursorWindow.h"
#include "Ui/CursorView.h"
#include "Ui/PanelRegistry.h"
#include "support/CursorScenes.h"
#include "support/GuiParity.h"
#include "support/SceneDataFiles.h"
#include "support/TemporaryFolder.h"
#include "support/TextureFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <memory>
#include <string_view>
#include <vector>

// The views the cursor and the map banner fill (over the world Task 6), over the states recorded before the split
// (support/CursorScenes.h; test_cursor_scenes holds their quads, hand-offs and rand() against the recordings).
namespace
{
using Client::Core::PixelSize;
using Client::Tests::CursorScreens;
using Client::Tests::CursorState;
using Client::Tests::DrawnFrame;
using Client::Ui::CursorKind;
using Client::Ui::CursorView;

struct Expected
{
    std::string_view state;
    CursorKind kind = CursorKind::Normal;
    std::int32_t talkFrame = 0;
};

constexpr std::array<Expected, 31> Kinds{{
    {"normal", CursorKind::Normal},
    {"apretado", CursorKind::Pressed},
    {"a-mano-no-mover", CursorKind::DoNotMove},
    {"recoger", CursorKind::PickUp},
    {"hablar-0", CursorKind::Talk, 0},
    {"hablar-1", CursorKind::Talk, 1},
    {"hablar-2", CursorKind::Talk, 2},
    {"hablar-3", CursorKind::Talk, 3},
    {"hablar-4", CursorKind::Talk, 4},
    {"hablar-5", CursorKind::Talk, 5},
    {"apoyarse", CursorKind::Lean},
    {"sentarse", CursorKind::Sit},
    {"atacar", CursorKind::Attack},
    {"atacar-asedio", CursorKind::SiegeAttack},
    {"elegido-no-atacable", CursorKind::Normal},
    {"elegido-sobre-la-ui", CursorKind::Normal},
    {"elegido-en-zona-segura", CursorKind::Normal},
    {"comandos", CursorKind::Commands},
    {"comandos-con-elegido", CursorKind::Commands},
    {"reparar", CursorKind::Repair},
    {"reparar-girado", CursorKind::RepairTurned},
    {"reparar-derecho", CursorKind::RepairUpright},
    {"dialogo", CursorKind::Normal},
    {"dialogo-apretado", CursorKind::Normal},
    {"teclado-sobre-un-item", CursorKind::Normal},
    {"esquina", CursorKind::Normal},
    {"ultimo-pixel", CursorKind::Normal},
    {"entrada-normal", CursorKind::Normal},
    {"entrada-apretado", CursorKind::Pressed},
    {"seleccion-normal", CursorKind::Normal},
    {"seleccion-apretado", CursorKind::Pressed},
}};

const Expected& ExpectedOf(std::string_view state)
{
    const auto found = std::ranges::find(Kinds, state, &Expected::state);
    EXPECT_NE(found, Kinds.end()) << state;
    return found == Kinds.end() ? Kinds.front() : *found;
}

bool IsFrontEnd(std::string_view state)
{
    return state.starts_with("entrada-") || state.starts_with("seleccion-");
}

class CursorViewsTest : public ::testing::TestWithParam<PixelSize>
{
};

// The mouse's edges: the corner of 640 x 480 (0, 0) and its last unit (639, 479), at (x - 2, y - 2).
void ExpectTheEdges(std::string_view state, const CursorView& view, float scale)
{
    if (state == "esquina")
    {
        EXPECT_EQ(view.left, -2.0f * scale);
        EXPECT_EQ(view.top, -2.0f);
    }
    if (state == "ultimo-pixel")
    {
        EXPECT_EQ(view.left, 639.0f - (2.0f * scale));
        EXPECT_EQ(view.top, 477.0f);
    }
}

// Each state's view: its kind, talk frame, width and, at the mouse's edges, place.
void ExpectTheViewHoldsTheCursor(std::string_view state, const CursorView& view, PixelSize screen)
{
    const float scale = screen.width == 1920 ? 0.75f : 1.0f;
    const Expected& expected = ExpectedOf(state);
    // At 1920 x 1080 the ray through the screen's corner picks an object to lean against.
    const bool leansAtTheCorner = state == "esquina" && screen.width == 1920;
    EXPECT_EQ(view.kind, leansAtTheCorner ? CursorKind::Lean : expected.kind) << state;
    EXPECT_EQ(view.talkFrame, expected.talkFrame) << state;
    EXPECT_EQ(view.width, 24.0f * scale) << state;
    ExpectTheEdges(state, view, scale);
}

// The batch the recorded frame left after the cursor is the one ShowTheGameCursor leaves, whatever it got.
void ExpectTheHandOffIsThePortedOne(std::string_view state, const DrawnFrame& drawn)
{
    ASSERT_TRUE(drawn.shown.has_value()) << state;
    ASSERT_FALSE(drawn.pieces.empty()) << state;
    EXPECT_EQ(drawn.shown.value_or(Client::Tests::BatchHandOff{}), drawn.pieces.back().drawn.handOff) << state;
}

TEST_P(CursorViewsTest, TheViewsHoldTheCursor)
{
    const PixelSize screen = GetParam();
    ASSERT_EQ(Client::Tests::CursorStates().size(), Kinds.size());
    for (const CursorState& state : Client::Tests::CursorStates())
    {
        const DrawnFrame drawn = Client::Tests::DrawnCursorState(state, screen);
        ASSERT_TRUE(drawn.view.has_value()) << state.name;
        ExpectTheViewHoldsTheCursor(state.name, drawn.view.value_or(CursorView{}), screen);
        // Two in the game, one in the front end.
        EXPECT_EQ(drawn.pieces.size(), IsFrontEnd(state.name) ? 1u : 2u) << state.name;
        if (!IsFrontEnd(state.name))
            ExpectTheHandOffIsThePortedOne(state.name, drawn);
    }
}

INSTANTIATE_TEST_SUITE_P(Screens, CursorViewsTest, ::testing::ValuesIn(CursorScreens),
                         [](const ::testing::TestParamInfo<PixelSize>& screen)
                         { return std::format("At{}", screen.param.width); });

// A word apart for each kind of 0x61ccb0's table: the documents choose their art by it.
TEST(CursorKindTest, EachKindHasItsWord)
{
    constexpr std::array<std::string_view, 13> Words{
        "normal", "apretado",      "no-mover", "recoger", "hablar",         "apoyarse",       "sentarse",
        "atacar", "atacar-asedio", "comandos", "reparar", "reparar-girado", "reparar-derecho"};
    for (std::size_t index = 0; index < Words.size(); ++index)
        EXPECT_EQ(Client::GameGui::KindOf(static_cast<CursorKind>(index)), Words[index]) << index;
}

// A banner over a world of its own, with its images in a data folder.
struct Banner
{
    Client::Tests::TemporaryFolder data{"cursor-views-banner"};
    std::unique_ptr<Client::Kernel::WorldState> world = std::make_unique<Client::Kernel::WorldState>();
    Client::Crt::CrtRandom random;
    Client::Ui::PanelRegistry panels{*world, random};
    Client::Hud::MapBanner banner = Client::Hud::MakeTheMapBanner();

    Banner()
    {
        Client::Tests::WriteSceneFile(data.Path(), "Interface/lorencia.OZT", Client::Tests::PlainOzt(4, 4));
        Client::Hud::ResetTheMapBanner(banner, 0);
    }

    void Arrive(std::int32_t map)
    {
        Client::Hud::ShowTheMapBanner(banner, Client::Maps::MapId{static_cast<std::uint8_t>(map)});
        const auto uploaded = Client::Hud::CheckTheMapBanner(banner, data.Path());
        ASSERT_TRUE(uploaded.HasValue()) << uploaded.Error();
    }

    Client::Hud::MapBannerView Fill()
    {
        return Client::Hud::FillTheMapBanner(banner, 0, Client::Kernel::OriginalStepTime(), panels, {1024, 768});
    }
};

TEST(MapBannerViewTest, TheBannerHoldsItsFadeAndPlace)
{
    Banner scene;
    scene.Arrive(0);
    const Client::Hud::MapBannerView view = scene.Fill();

    EXPECT_TRUE(view.shown);
    EXPECT_EQ(view.image, "Data/Interface/lorencia.tga");
    // One step of 0.015 from 0.2.
    EXPECT_EQ(view.opacity, scene.banner.alpha);
    EXPECT_NEAR(view.opacity, 0.215f, 1e-6f);
    constexpr PixelSize Screen{1024, 768};
    const Client::Hud::MapBannerQuad at = Client::Hud::MapBannerQuadOf(
        scene.panels.WorldWidth(), Client::Render::RatioX(Screen), Client::Render::RatioY(Screen));
    EXPECT_EQ(view.left, at.x);
    EXPECT_EQ(view.top, at.y);
}

TEST(MapBannerViewTest, TheBannerKeepsTheLastImageThatLoaded)
{
    Banner scene;
    scene.Arrive(0);
    std::filesystem::create_directories(scene.data.Path() / "Interface");
    std::ofstream(scene.data.Path() / "Interface" / "devias.OZT", std::ios::binary) << "not an image";
    scene.Arrive(2);

    EXPECT_EQ(scene.Fill().image, "Data/Interface/lorencia.tga");
}

TEST(MapBannerViewTest, ABannerThatIsOffDoesNotReadTheWorldsWidth)
{
    Banner scene;
    // With the inventory open the width's queries read the trade's protected byte, which takes a rand().
    scene.world->Panels().inventory = 1;
    const std::uint32_t before = scene.random.State();
    const Client::Hud::MapBannerView off = scene.Fill();
    EXPECT_EQ(off, Client::Hud::MapBannerView{});
    EXPECT_EQ(scene.random.State(), before);

    scene.Arrive(0);
    EXPECT_TRUE(scene.Fill().shown);
    EXPECT_NE(scene.random.State(), before) << "on, the width's queries take their rand()";
}
} // namespace
