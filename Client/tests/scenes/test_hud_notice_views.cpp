#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Hud/HeroNoticesDrawing.h"
#include "Hud/HeroNoticesView.h"
#include "Kernel/HudState.h"
#include "Tables/GameData.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/SlidesDrawing.h"
#include "Ui/SlidesView.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeScenes.h"
#include "support/SceneDataFiles.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>
#include <vector>

// The status icons, the hero's warnings, the macro time and the slide banner as views (interface step 6, family 5, chat
// Task 8): what the HUD's frame fills. The ported drawing from those views is held to data/hud-notices/ by
// test_hud_notices_record.cpp.
namespace
{
using Client::Hud::HeroNoticeLayer;
using Client::Hud::HeroNoticesView;
using Client::Tests::DrawnHud;
using Client::Tests::DrawnVertex;
using Client::Tests::HudLayer;
using Client::Tests::HudScene;
using Client::Tests::HudState;

// What the ports were handed, the last of each layer, and the HUD's state at that point.
struct Shown
{
    std::vector<HeroNoticeLayer> layers;
    HeroNoticesView icons;
    HeroNoticesView warnings;
    HeroNoticesView macro;
    Client::Ui::SlidesView slides;
    int slideShows = 0;
    // The tooltip's line 3 when the icons were shown, and the rand() state then.
    std::string helpLineAtTheIcons;
    std::uint32_t randAtTheIcons = 0;
};

// Ports that keep the views and draw nothing.
void Keep(HudScene& scene, Shown& shown)
{
    scene.heroNotices.show = [&scene, &shown](HeroNoticeLayer layer, const HeroNoticesView& view)
    {
        shown.layers.push_back(layer);
        if (layer == HeroNoticeLayer::Icons)
        {
            shown.icons = view;
            shown.helpLineAtTheIcons = scene.world.Hud().tooltip.text[3];
            shown.randAtTheIcons = scene.random.State();
        }
        else if (layer == HeroNoticeLayer::Warnings)
            shown.warnings = view;
        else
            shown.macro = view;
    };
    scene.slides.show = [&shown](const Client::Ui::SlidesView& view)
    {
        shown.slides = view;
        ++shown.slideShows;
    };
}

// Ports that draw the views as the HUD does without documents.
void Draw(HudScene& scene)
{
    scene.heroNotices.show = [&scene](HeroNoticeLayer layer, const HeroNoticesView& view)
    {
        const auto drawn = Client::Hud::DrawHeroNoticesView(layer, view, scene.sprites, scene.tap);
        EXPECT_TRUE(drawn.HasValue()) << (drawn.HasValue() ? "" : drawn.Error());
    };
    scene.slides.show = [&scene](const Client::Ui::SlidesView& view)
    { Client::Ui::DrawSlidesView(view, scene.sprites, scene.tap); };
}

class HudNoticeViewsTest : public Client::Tests::GoldenDataTest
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

    static const HudState* StateNamed(std::string_view name)
    {
        const auto states = Client::Tests::HudNoticeStates();
        const auto state = std::ranges::find(states, name, &HudState::name);
        return state == states.end() ? nullptr : &*state;
    }

    Shown ShownBy(std::string_view name, const Client::Tables::GameData& data)
    {
        Shown shown;
        const HudState* state = StateNamed(name);
        EXPECT_NE(state, nullptr) << name;
        if (state != nullptr)
        {
            static_cast<void>(Client::Tests::DrawnHudState(*state, Client::Tests::HudScreens[0], data,
                                                           [&shown](HudScene& scene) { Keep(scene, shown); }));
        }
        return shown;
    }

    Shown ShownBy(std::string_view name)
    {
        return ShownBy(name, m_data);
    }

    // The line of `state` at 1024 x 768 in data/hud-notices/after.txt, without its name and size.
    static std::string RecordedAfter(std::string_view name)
    {
        const std::string start = std::format("{} 1024x768 ", name);
        const auto lines =
            Client::Tests::ReadLines(std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "hud-notices" / "after.txt");
        for (const std::string& line : lines)
        {
            if (line.starts_with(start))
                return line.substr(start.size());
        }
        ADD_FAILURE() << "no after line of " << name;
        return {};
    }

    Client::Tables::GameData m_data;
};

TEST_F(HudNoticeViewsTest, TheViewsHoldWhatTheHudDraws)
{
    const Shown icons = ShownBy("icons-all");
    ASSERT_EQ(icons.layers, (std::vector<HeroNoticeLayer>{HeroNoticeLayer::Icons, HeroNoticeLayer::Warnings,
                                                          HeroNoticeLayer::Macro}));
    ASSERT_EQ(icons.icons.icons.size(), 8u);
    const std::array<std::string_view, 8> atlases{"habilidad2", "habilidad",  "habilidad2", "habilidad2",
                                                  "habilidad2", "habilidad2", "estado",     "estado"};
    const std::array<int, 8> cells{18, 52, 7, 10, 12, 13, 0, 1};
    for (std::size_t at = 0; at < 8; ++at)
    {
        EXPECT_EQ(icons.icons.icons[at].left, 180 + 25 * static_cast<int>(at)) << at;
        EXPECT_EQ(icons.icons.icons[at].atlas, atlases[at]) << at;
        EXPECT_EQ(icons.icons.icons[at].cell, cells[at]) << at;
        EXPECT_FALSE(icons.icons.icons[at].hovered) << at;
    }
    EXPECT_FALSE(icons.icons.help);
    EXPECT_FALSE(icons.macro.macro.shown);
    EXPECT_EQ(icons.slideShows, 1);
    EXPECT_TRUE(icons.slides.queues.empty());

    const Shown ammo = ShownBy("helper-with-arrows");
    ASSERT_EQ(ammo.warnings.ammo.size(), 1u);
    EXPECT_EQ(ammo.warnings.ammo[0].top, 4);
    EXPECT_FALSE(ammo.warnings.ammo[0].text.empty());
    ASSERT_TRUE(ammo.warnings.helper.shown);
    EXPECT_EQ(ammo.warnings.helper.top, 24);
    EXPECT_FLOAT_EQ(ammo.warnings.helper.gaugeTop, 36.0f);
    EXPECT_EQ(ammo.warnings.helper.end, static_cast<int>(ammo.warnings.helper.gaugeLeft) + 50);
    EXPECT_FALSE(ammo.warnings.summon.shown);
    ASSERT_EQ(ShownBy("arrows-and-bolts").warnings.ammo.size(), 2u);

    const Shown summon = ShownBy("summon-37");
    ASSERT_TRUE(summon.warnings.summon.shown);
    EXPECT_EQ(summon.warnings.summon.fill, 18);
    EXPECT_EQ(summon.warnings.summon.top, 4);
    EXPECT_FLOAT_EQ(summon.warnings.summon.gaugeTop, 16.0f);

    const Shown macro = ShownBy("macro-51");
    ASSERT_TRUE(macro.macro.macro.shown);
    EXPECT_EQ(macro.macro.macro.fill, 25);
}

TEST_F(HudNoticeViewsTest, TheBannersViewHoldsItsQueue)
{
    const Shown banner = ShownBy("banner-normal-scrolling");
    ASSERT_EQ(banner.slides.queues.size(), 1u);
    const Client::Ui::SlideQueueView& queue = banner.slides.queues[0];
    EXPECT_EQ(queue.opacity, 205);
    EXPECT_FALSE(queue.bold);
    EXPECT_TRUE(queue.textShown);
    EXPECT_NE(queue.text.find("Bienvenidos a MuRet"), std::string::npos);
    EXPECT_FLOAT_EQ(queue.above.top, static_cast<float>(queue.top - 3));
    EXPECT_FLOAT_EQ(queue.band.top, static_cast<float>(queue.top - 2));
    EXPECT_EQ(queue.band.alpha, 180);
    EXPECT_EQ(queue.above.alpha, 205);
    EXPECT_EQ(queue.textColor & 0xffffffU, 0x8cdcffU);
    EXPECT_TRUE(ShownBy("banner-slides-off").slides.queues.empty());
    const Shown bold = ShownBy("banner-bold-clipped-at-left");
    ASSERT_EQ(bold.slides.queues.size(), 1u);
    EXPECT_TRUE(bold.slides.queues[0].bold);
    EXPECT_LT(bold.slides.queues[0].clipLeft, 0);
}

// Ports that draw the views give the frame the HUD gives without them: the same quads, the same batch for the next
// piece, the same rand() and writes. A status help's box then comes after the icons' layer, not after its icon.
TEST_F(HudNoticeViewsTest, TheSplitDrawsTheSameNotices)
{
    for (const HudState& state : Client::Tests::HudNoticeStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::HudScreens)
        {
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const DrawnHud ported = Client::Tests::DrawnHudState(state, screen, m_data);
            const DrawnHud split = Client::Tests::DrawnHudState(state, screen, m_data, Draw);
            EXPECT_EQ(split.after, ported.after);
            EXPECT_EQ(split.drawn.handOff, ported.drawn.handOff);
            EXPECT_EQ(split.in, ported.in);
            if (state.layer != HudLayer::StatusHelp)
            {
                Client::Tests::ExpectTheSameVertices(split.drawn.vertices, ported.drawn.vertices);
                continue;
            }
            std::vector<DrawnVertex> boxLast = ported.plain;
            boxLast.insert(boxLast.end(), ported.drawn.vertices.begin(), ported.drawn.vertices.end());
            Client::Tests::ExpectTheSameVertices(split.whole, boxLast);
        }
    }
}

// The fills keep every read and write: with ports that draw nothing, the rand(), the DC, the measures, the flags and
// the queues are the recording's.
TEST_F(HudNoticeViewsTest, TheMeasuresStayIn0x77f31b8)
{
    for (const HudState& state : Client::Tests::HudNoticeStates())
    {
        SCOPED_TRACE(state.name);
        Shown shown;
        const DrawnHud kept = Client::Tests::DrawnHudState(state, Client::Tests::HudScreens[0], m_data,
                                                           [&shown](HudScene& scene) { Keep(scene, shown); });
        const std::string recorded = RecordedAfter(state.name);
        EXPECT_EQ(kept.after.substr(0, kept.after.find(" tip[")), recorded.substr(0, recorded.find(" tip[")));
    }
}

// 0x42a735: the hovered icon's help is read at its turn of the loop, so its lines are written when the icons are shown,
// and the frame's rand() is the recording's.
TEST_F(HudNoticeViewsTest, TheStatusHelpKeepsItsReadsInTheLoop)
{
    Shown shown;
    const HudState* state = StateNamed("help-icon-800");
    ASSERT_NE(state, nullptr);
    // A help's state also plays a second scene with the mouse away: the views are the first one's.
    bool first = true;
    const DrawnHud kept = Client::Tests::DrawnHudState(*state, Client::Tests::HudScreens[0], m_data,
                                                       [&shown, &first](HudScene& scene)
                                                       {
                                                           if (first)
                                                               Keep(scene, shown);
                                                           else
                                                               Draw(scene);
                                                           first = false;
                                                       });
    ASSERT_EQ(shown.icons.icons.size(), 8u);
    for (std::size_t at = 0; at < 8; ++at)
        EXPECT_EQ(shown.icons.icons[at].hovered, at == 2) << at;
    ASSERT_TRUE(shown.icons.help);
    EXPECT_EQ(shown.icons.help->x, 240);
    EXPECT_EQ(shown.icons.help->y, 29);
    EXPECT_EQ(shown.icons.help->lines, 5);
    EXPECT_FALSE(shown.helpLineAtTheIcons.empty());
    const std::string recorded = RecordedAfter("help-icon-800");
    EXPECT_EQ(kept.after.substr(0, kept.after.find(' ')), recorded.substr(0, recorded.find(' ')));
}

TEST_F(HudNoticeViewsTest, TheDurabilityWritesItsWarnings)
{
    const std::array<std::pair<std::string_view, std::string_view>, 4> kinds{{{"durability-broken", "rota"},
                                                                              {"durability-20", "casi-rota"},
                                                                              {"durability-30", "muy-gastada"},
                                                                              {"durability-50", "gastada"}}};
    for (const auto& [name, kind] : kinds)
    {
        const Shown shown = ShownBy(name);
        ASSERT_TRUE(shown.warnings.durability.shown) << name;
        ASSERT_EQ(shown.warnings.durability.rows.size(), 1u) << name;
        EXPECT_EQ(shown.warnings.durability.rows[0].kind, kind) << name;
    }
    EXPECT_FALSE(ShownBy("durability-trade-open").warnings.durability.shown);
    const Shown every = ShownBy("durability-every-slot");
    ASSERT_EQ(every.warnings.durability.rows.size(), 11u);
    for (std::size_t at = 1; at < every.warnings.durability.rows.size(); ++at)
    {
        EXPECT_EQ(every.warnings.durability.rows[at].top, every.warnings.durability.rows[at - 1].top + 12) << at;
    }

    // The items' warnings (+0x... of each, which the inventory reads) are written by the fill.
    const HudState* state = StateNamed("durability-every-slot");
    ASSERT_NE(state, nullptr);
    Shown unused;
    const DrawnHud kept = Client::Tests::DrawnHudState(*state, Client::Tests::HudScreens[0], m_data,
                                                       [&unused](HudScene& scene) { Keep(scene, unused); });
    EXPECT_NE(kept.after.find("warn[7,7,7,7,7,7,7,7,0,7,7,7,]"), std::string::npos) << kept.after;
}

// Text.bmd's and Item.bmd's bytes are Windows-1252: the views hold them in UTF-8.
TEST_F(HudNoticeViewsTest, TextsComeComposedInUtf8)
{
    Client::Tables::GameData named = m_data;
    // Text 355 is the Uniria's name.
    named.text = Client::Tests::MakeTextTable({{355, std::string(Client::Tests::HudNandu)}});
    const Shown shown = ShownBy("helper-uniria", named);
    ASSERT_TRUE(shown.warnings.helper.shown);
    EXPECT_EQ(shown.warnings.helper.text, "\xC3\x91"
                                          "and\xC3\xBA");
}
} // namespace
