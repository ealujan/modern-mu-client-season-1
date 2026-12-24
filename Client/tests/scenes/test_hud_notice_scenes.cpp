#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Hud/HeroNoticesView.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Kernel/ItemState.h"
#include "Tables/ModelSlot.h"
#include "Render/SpriteVertex.h"
#include "Tables/ItemCode.h"
#include "Ui/HudPrimitives.h"
#include "Render/PackedColor.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/SlideBanner.h"
#include "support/HudNoticeDocuments.h"
#include "support/GuiScenes.h"
#include "Ui/SlidesView.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <memory>
#include <utility>

// The presses on the HUD's notices (chat Task 2) with season1's documents drawing them (chat Task 9): whatever each
// frame left with the ported drawing it must leave now (data/hud-notices/presses.txt).
namespace
{
using Client::Tests::HudScene;

std::array<std::uint32_t, 4> BitsOfColor(const Client::Render::Color& color)
{
    return {std::bit_cast<std::uint32_t>(color.red), std::bit_cast<std::uint32_t>(color.green),
            std::bit_cast<std::uint32_t>(color.blue), std::bit_cast<std::uint32_t>(color.alpha)};
}

// The game's own scene, with a status icon and the macro brake on.
class HudNoticeGameTest : public Client::Tests::GuiScene
{
protected:
    void TheWorld() override
    {
        m_world->Hero().flags78 = 0x200;
        m_world->Hud().macroTime = Client::Ui::MacroLockSteps;
    }
};

// The game scene opens the notices' documents itself, and their flushes are at the HUD's stages: the icons' before the
// macro's.
TEST_F(HudNoticeGameTest, TheNoticesAreDrawnAtTheirPoints)
{
    EXPECT_TRUE(DocumentOpen("estados"));
    EXPECT_TRUE(DocumentOpen("macro"));
    const std::size_t points = m_guiPoints.size();

    Run("drawn");

    std::optional<std::size_t> icons;
    std::optional<std::size_t> macro;
    for (std::size_t at = points; at < m_guiPoints.size(); ++at)
    {
        const GuiPoint& point = m_guiPoints[at];
        if (!icons && point.drew && point.texts.empty())
            icons = at;
        if (std::ranges::find(point.texts, "Macro Time") != point.texts.end())
            macro = at;
    }
    ASSERT_TRUE(macro.has_value()) << "the macro time's document drew its text";
    ASSERT_TRUE(icons.has_value()) << "the status icon's document drew";
    EXPECT_LT(*icons, *macro);
}

// The helper's name and gauge over the macro's: the text that follows takes the colour the gauge's fill leaves.
class HudNoticeHelperGameTest : public HudNoticeGameTest
{
protected:
    void TheWorld() override
    {
        HudNoticeGameTest::TheWorld();
        Client::Kernel::ItemState& helper = m_world->OwnCharacter().equipment[8];
        helper.id = Client::Tables::Word(Client::Tables::ItemCodes::GuardianAngel);
        helper.durability = 100;
        m_world->Hero().pet.model = Client::Tables::Word(Client::Tables::ItemModels::GuardianAngel);
        // With the trade open there are no durability warnings, which would set the colour back to white.
        m_world->Panels().trade = 1;
    }
};

// The scene's own port gives the documents the batch's colour: after the helper's gauge, "Macro Time" is its fill's.
TEST_F(HudNoticeHelperGameTest, TheMacrosTextTakesTheHelpersGaugeColour)
{
    Run("drawn");

    const std::array<std::uint32_t, 4> fill = BitsOfColor(Client::Ui::GaugeFillColor(false));
    bool seen = false;
    for (const GuiPoint& point : m_guiPoints)
    {
        if (std::ranges::find(point.texts, "Macro Time") == point.texts.end())
            continue;
        seen = true;
        ASSERT_FALSE(point.textColors.empty());
        for (const std::array<std::uint32_t, 4>& color : point.textColors)
            EXPECT_EQ(color, fill);
    }
    EXPECT_TRUE(seen) << "the macro time's document drew its text";
}

class HudNoticeScenesTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Client::Tests::HudNoticeArtSlots);
        ASSERT_FALSE(HasFailure());
        m_notices.emplace(Client::Tests::HudScreens[1]);
        ASSERT_TRUE(m_notices->Opened());
    }

    // A fresh scene at 1920 x 1080 with the documents, whose shows are counted.
    std::unique_ptr<HudScene> Scene()
    {
        auto scene = std::make_unique<HudScene>(m_data, Client::Tests::HudScreens[1]);
        Client::Tests::StartTheHudScene(*scene);
        m_notices->Install(*scene, *m_art);
        const auto notices = scene->heroNotices.show;
        scene->heroNotices.show =
            [this, notices](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
        {
            ++m_shows;
            notices(layer, view);
        };
        const auto slides = scene->slides.show;
        scene->slides.show = [this, slides](const Client::Ui::SlidesView& view)
        {
            ++m_shows;
            slides(view);
        };
        return scene;
    }

    // One frame, with the mouse where the last press put it, and its line.
    void Frame(HudScene& scene, std::string_view note)
    {
        const int before = m_shows;
        m_played.push_back(std::format("{} | {}", note, Client::Tests::DrawTheHudFrame(scene)));
        // The icons, the warnings, the macro and the banner, each once.
        EXPECT_EQ(m_shows - before, 4) << note;
        scene.mouse = Client::Tests::HudAway;
    }

    void Icons()
    {
        m_played.emplace_back("stretch icons");
        const auto scene = Scene();
        scene->world.Hero().flags78 = 0x200 | 0x400 | 0x800 | 0x1000 | 0x2000 | 0x4000 | 0x8000 | 0x10000;
        for (int index = 0; index < 8; ++index)
        {
            scene->mouse = Client::Ui::Point{180 + 25 * index + 10, 13};
            Frame(*scene, std::format("hover-icon-{}", index));
            Frame(*scene, std::format("idle-after-icon-{}", index));
        }
    }

    // What the banner's queue gets from the notice 0x0D of type 10 to 15 and the UI step.
    static void QueueTheNotice(HudScene& scene, int type, std::string_view text)
    {
        constexpr std::uint32_t Now = 1000;
        const auto speed = static_cast<float>(static_cast<double>(25) * static_cast<double>(0.1f));
        Client::Kernel::HudState& hud = scene.world.Hud();
        Client::Ui::QueueTheSlide(hud.slides, 1, 0, text, type - 10, speed, Client::Render::PackedColor{0xff8cdcffu});
        const auto stepped = Client::Ui::StepTheSlides(
            hud.slides, Client::Ui::SlideStepContext{
                            .measure = &scene.tap, .dcFont = hud.dcFont, .screen = scene.screen, .now = Now});
        EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
    }

    void Banner()
    {
        m_played.emplace_back("stretch banner");
        const auto scene = Scene();
        Client::Ui::ResetTheSlideQueues(scene->world.Hud().slides, 1000);
        QueueTheNotice(*scene, 10, "Aviso del servidor para todos los jugadores");
        Frame(*scene, "notice-arrives");
        for (int at = 0; at < 8; ++at)
            Frame(*scene, "fading-in");
        for (int at = 0; at < 2; ++at)
        {
            const Client::Ui::SlideQueue& queue = scene->world.Hud().slides.normal;
            scene->mouse = Client::Ui::Point{queue.x + 20, queue.y + queue.lineHeight / 2};
            Frame(*scene, "mouse-over-the-band");
        }
        Frame(*scene, "idle-after-the-band");
        Frame(*scene, "idle");
        QueueTheNotice(*scene, 13, "Aviso grueso");
        Frame(*scene, "bold-notice-arrives");
        for (int at = 0; at < 9; ++at)
            Frame(*scene, "bold-takes-over");
    }

    static void RunTheSteps(HudScene& scene, int steps)
    {
        for (int step = 0; step < steps; ++step)
        {
            const auto stepped =
                Client::Chat::StepTheMessageClocks(scene.world, scene.world.States().chat, scene.tap, scene.screen);
            EXPECT_TRUE(stepped.HasValue()) << (stepped.HasValue() ? "" : stepped.Error());
        }
    }

    void Macro()
    {
        m_played.emplace_back("stretch macro");
        const auto scene = Scene();
        scene->world.Hud().macroTime = Client::Ui::MacroLockSteps;
        Frame(*scene, "macro-said");
        Frame(*scene, "idle");
        RunTheSteps(*scene, 49);
        Frame(*scene, "49-steps");
        Frame(*scene, "idle");
        RunTheSteps(*scene, 50);
        Frame(*scene, "50-steps");
        Frame(*scene, "idle");
        RunTheSteps(*scene, 1);
        Frame(*scene, "runs-out");
        Frame(*scene, "idle");
    }

    Client::Tables::GameData m_data;
    std::optional<Client::Tests::BarArt> m_art;
    std::optional<Client::Tests::HudNoticeDocuments> m_notices;
    std::vector<std::string> m_played;
    int m_shows = 0;
};

// The helper's gauge leaves its fill's colour, in which the summon's name is then drawn; the helper's own name, before
// the gauge, is white.
TEST_F(HudNoticeScenesTest, TheSummonsNameTakesTheHelpersGaugeColour)
{
    const std::unique_ptr<HudScene> scene = Scene();
    const auto states = Client::Tests::HudNoticeStates();
    const auto helper = std::ranges::find(states, "helper-guardian-angel", &Client::Tests::HudState::name);
    ASSERT_NE(helper, states.end());
    Client::Tests::HudWorld world = scene->AsWorld();
    helper->setUp(world);
    scene->world.Hud().summonLife = 100;

    static_cast<void>(Client::Tests::DrawTheHudFrame(*scene));

    const std::array<std::uint32_t, 4> fill = BitsOfColor(Client::Ui::GaugeFillColor(false));
    const std::array<std::uint32_t, 4> white = BitsOfColor(Client::Render::Color{});
    // In the warnings' canvas the summon's name is left of the helper's.
    float tintedRight = 0.0f;
    float whiteLeft = static_cast<float>(Client::Tests::HudScreens[1].width);
    for (const Client::Tests::DrawnVertex& vertex : m_notices->drawn)
    {
        if (vertex.texture.empty())
            continue;
        const float x = std::bit_cast<float>(vertex.bits[0]);
        ASSERT_TRUE(vertex.color == fill || vertex.color == white);
        if (vertex.color == fill)
            tintedRight = std::max(tintedRight, x);
        else
            whiteLeft = std::min(whiteLeft, x);
    }
    EXPECT_GT(tintedRight, 0.0f) << "no text in the fill's colour";
    EXPECT_LT(tintedRight, whiteLeft);
}

TEST_F(HudNoticeScenesTest, ThePressesDoWhatTheyDid)
{
    Icons();
    Banner();
    Macro();
    const std::vector<std::string> recorded =
        Client::Tests::ReadLines(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "hud-notices" / "presses.txt");
    ASSERT_EQ(m_played.size(), recorded.size());
    for (std::size_t at = 0; at < recorded.size(); ++at)
        EXPECT_EQ(m_played[at], recorded[at]) << "line " << at;
}

// The hover is asked where the document put the icon (its zone `icon`): a skin that moves the icons moves their help.
// The skin `movida` puts them 100 units lower. Before its first layout the original's rectangle answers.
TEST_F(HudNoticeScenesTest, AMovedIconMovesItsHelp)
{
    // RmlUi has one state per process: the fixture's host goes before the skin's.
    m_notices.reset();
    Client::Tests::GuiSkins skins;
    Client::Tests::HudNoticeDocuments moved(Client::Tests::HudScreens[1], &skins, "movida");
    ASSERT_TRUE(moved.Opened());
    HudScene scene(m_data, Client::Tests::HudScreens[1]);
    Client::Tests::StartTheHudScene(scene);
    scene.world.Hero().flags78 = 0x200;
    moved.Install(scene, *m_art);
    std::optional<Client::Hud::HeroNoticesView> icons;
    const auto show = scene.heroNotices.show;
    scene.heroNotices.show =
        [&icons, show](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
    {
        if (layer == Client::Hud::HeroNoticeLayer::Icons)
            icons = view;
        show(layer, view);
    };
    const auto helped = [&](Client::Ui::Point mouse)
    {
        scene.mouse = mouse;
        static_cast<void>(Client::Tests::DrawTheHudFrame(scene));
        return icons.has_value() && icons->help.has_value();
    };
    const Client::Ui::Point original{190, 13};
    const Client::Ui::Point below{190, 113};

    EXPECT_TRUE(helped(original)) << "no layout yet";
    EXPECT_FALSE(helped(original));
    EXPECT_TRUE(helped(below));
    EXPECT_FALSE(helped({180, 113})) << "the zone's left side is outside, as the original's";
    EXPECT_TRUE(helped({199, 124}));
    EXPECT_FALSE(helped({200, 113}));
    EXPECT_FALSE(helped({190, 101})) << "the zone's top side is outside";
    EXPECT_TRUE(helped({190, 102}));
    EXPECT_FALSE(helped({190, 125})) << "the zone's bottom side is outside";
    Client::Tests::ExpectNoWarning(moved.documents.sink);
}
} // namespace
