#include "Chat/GameMessages.h"
#include "Core/PixelSize.h"
#include "Hud/HeroNoticesDrawing.h"
#include "Hud/HeroNoticesView.h"
#include "Kernel/ActorState.h"
#include "Kernel/HudState.h"
#include "Render/PackedColor.h"
#include "Tables/GameData.h"
#include "Ui/ChatInput.h"
#include "Ui/SlideBanner.h"
#include "Ui/SlidesDrawing.h"
#include "Ui/SlidesView.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeScenes.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
#include <memory>
#include <utility>

// The presses on the HUD's notices (chat Task 2) with each notice drawn from its view through the ports the documents
// take (chat Task 8): whatever each frame left without them it must leave now (data/hud-notices/presses.txt).
namespace
{
using Client::Tests::HudScene;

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
    }

    // A fresh scene at 1920 x 1080 whose ports count the shows and draw the views.
    std::unique_ptr<HudScene> Scene()
    {
        auto scene = std::make_unique<HudScene>(m_data, Client::Tests::HudScreens[1]);
        Client::Tests::StartTheHudScene(*scene);
        HudScene* at = scene.get();
        scene->heroNotices.show =
            [this, at](Client::Hud::HeroNoticeLayer layer, const Client::Hud::HeroNoticesView& view)
        {
            ++m_shows;
            const auto drawn = Client::Hud::DrawHeroNoticesView(layer, view, at->sprites, at->tap);
            EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
        };
        scene->slides.show = [this, at](const Client::Ui::SlidesView& view)
        {
            ++m_shows;
            Client::Ui::DrawSlidesView(view, at->sprites, at->tap);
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
    std::vector<std::string> m_played;
    int m_shows = 0;
};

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
} // namespace
