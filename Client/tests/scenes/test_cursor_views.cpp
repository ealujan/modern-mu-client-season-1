#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Hud/MapBanner.h"
#include "Hud/MapBannerView.h"
#include "Kernel/StepTime.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Render/ReferenceScreen.h"
#include "Render/TextureSlot.h"
#include "Ui/CursorDrawing.h"
#include "Ui/CursorView.h"
#include "Ui/PanelRegistry.h"
#include "support/CursorScenes.h"
#include "support/FakeTextureStore.h"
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
#include <utility>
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

TEST_P(CursorViewsTest, TheViewsHoldWhatTheCursorDraws)
{
    const PixelSize screen = GetParam();
    const float scale = screen.width == 1920 ? 0.75f : 1.0f;
    ASSERT_EQ(Client::Tests::CursorStates().size(), Kinds.size());
    for (const CursorState& state : Client::Tests::CursorStates())
    {
        const DrawnFrame drawn = Client::Tests::DrawnCursorState(state, screen);
        ASSERT_TRUE(drawn.view.has_value()) << state.name;
        const CursorView view = drawn.view.value_or(CursorView{});
        const Expected& expected = ExpectedOf(state.name);
        // At 1920 x 1080 the ray through the screen's corner picks an object to lean against.
        const bool leansAtTheCorner = state.name == "esquina" && screen.width == 1920;
        EXPECT_EQ(view.kind, leansAtTheCorner ? CursorKind::Lean : expected.kind) << state.name;
        EXPECT_EQ(view.talkFrame, expected.talkFrame) << state.name;
        EXPECT_EQ(view.width, 24.0f * scale) << state.name;
        ExpectTheEdges(state.name, view, scale);
    }
}

// Each piece the frame drew (two in the game, one in the front end) is the view's drawing, and the batch the recorded
// frame left after the cursor is the one ShowTheGameCursor leaves, whatever it got.
TEST_P(CursorViewsTest, TheSplitDrawsTheSameCursor)
{
    const PixelSize screen = GetParam();
    for (const CursorState& state : Client::Tests::CursorStates())
    {
        const DrawnFrame drawn = Client::Tests::DrawnCursorState(state, screen);
        ASSERT_TRUE(drawn.view.has_value()) << state.name;
        const auto own = Client::Tests::VerticesOfTheView(drawn.view.value_or(CursorView{}), screen);
        ASSERT_EQ(drawn.pieces.size(), IsFrontEnd(state.name) ? 1u : 2u) << state.name;
        for (const auto& piece : drawn.pieces)
            EXPECT_EQ(own, piece.drawn.vertices) << piece.drawn.name;
    }
}

TEST_P(CursorViewsTest, TheHandOffsAreThePortedOnes)
{
    const PixelSize screen = GetParam();
    for (const CursorState& state : Client::Tests::CursorStates())
    {
        if (IsFrontEnd(state.name))
            continue;
        const DrawnFrame drawn = Client::Tests::DrawnCursorState(state, screen);
        ASSERT_TRUE(drawn.shown.has_value()) << state.name;
        ASSERT_EQ(drawn.pieces.size(), 2u) << state.name;
        const Client::Tests::BatchHandOff shown = drawn.shown.value_or(Client::Tests::BatchHandOff{});
        const Client::Tests::BatchHandOff& ported = drawn.pieces.back().drawn.handOff;
        EXPECT_EQ(shown.color, ported.color) << state.name;
        EXPECT_EQ(shown.blend, ported.blend) << state.name;
        EXPECT_EQ(shown.alphaTest, ported.alphaTest) << state.name;
    }
}

INSTANTIATE_TEST_SUITE_P(Screens, CursorViewsTest, ::testing::ValuesIn(CursorScreens),
                         [](const ::testing::TestParamInfo<PixelSize>& screen)
                         { return std::format("At{}", screen.param.width); });

// The slots of 0x61ccb0, each the art of a kind and no kind without one, and a word apart for each kind.
TEST(CursorKindTest, EachSlotIsOneKindAndBack)
{
    constexpr std::array<std::pair<std::uint32_t, std::string_view>, 13> Arts{{
        {2, "normal"},
        {3, "apretado"},
        {0xa, "no-mover"},
        {5, "recoger"},
        {6, "hablar"},
        {8, "apoyarse"},
        {9, "sentarse"},
        {4, "atacar"},
        {0x68d, "atacar-asedio"},
        {0x65a, "comandos"},
        {7, "reparar"},
        {7, "reparar-girado"},
        {7, "reparar-derecho"},
    }};
    for (std::size_t index = 0; index < Arts.size(); ++index)
    {
        const auto kind = static_cast<CursorKind>(index);
        EXPECT_EQ(Client::Ui::SlotOf(kind).value, Arts[index].first) << index;
        EXPECT_EQ(Client::Ui::WordOf(kind), Arts[index].second) << index;
    }
}

TEST(CursorWidthTest, TheWidthIsExactlyTheScaledOne)
{
    for (const auto& [screen, width] : {std::pair{PixelSize{1920, 1080}, 18.0f}, {PixelSize{1024, 768}, 24.0f}})
    {
        const DrawnFrame drawn = Client::Tests::DrawnCursorState(Client::Tests::CursorStates().front(), screen);
        ASSERT_TRUE(drawn.view.has_value());
        EXPECT_EQ(drawn.view.value_or(CursorView{}).width, width) << screen.width;
    }
}

// The six places of 0x5ac2ee: the quarters of the talk cursor's art, frames 4 and 5 over 2 and 1.
TEST(CursorTalkTest, TheTalkFrameWalksItsSixPlaces)
{
    constexpr std::array<std::pair<float, float>, 6> Quarters{
        {{0.0f, 0.0f}, {0.5f, 0.0f}, {0.0f, 0.5f}, {0.5f, 0.5f}, {0.0f, 0.5f}, {0.5f, 0.0f}}};
    for (std::int32_t frame = 0; frame < 6; ++frame)
    {
        const CursorView view{.kind = CursorKind::Talk, .talkFrame = frame};
        const auto quad = Client::Ui::CursorViewQuad(view);
        EXPECT_EQ(quad.u, Quarters[static_cast<std::size_t>(frame)].first) << frame;
        EXPECT_EQ(quad.v, Quarters[static_cast<std::size_t>(frame)].second) << frame;
        EXPECT_EQ(quad.du, 0.5f) << frame;
        EXPECT_EQ(quad.dv, 0.5f) << frame;
    }
}

// A banner over a world of its own, with its images in a data folder.
struct Banner
{
    Client::Tests::TemporaryFolder data{"cursor-views-banner"};
    Client::Tests::FakeTextureStore textures;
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
        const auto uploaded = Client::Hud::UploadTheMapBanner(banner, data.Path(), textures);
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
