#include "Core/PixelSize.h"
#include "Gui/TooltipWindows.h"
#include "Render/GuiDrawList.h"
#include "Ui/TooltipView.h"
#include "Gui/HeroNoticeWindows.h"
#include "Hud/HeroNoticesView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/CodedLetters.h"
#include "support/DocumentBar.h"
#include "support/SkinDocuments.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/HudNoticeDocuments.h"
#include "support/TooltipDocuments.h"
#include "support/HudNoticeScenes.h"
#include "support/PortedSlides.h"
#include "Ui/SlidesView.h"
#include "support/PortedBar.h"

#include <gtest/gtest.h>

#include <array>
#include <bit>
#include <cstdint>
#include <algorithm>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's notice documents against the ported drawing (chat Task 9): each state of the status icons, the hero's
// warnings, the macro time and the slide banner gives the quads, the hand-off and the writes that chat Task 2 recorded
// before the drawing was deleted (data/hud-notices/). A status help's box is the tooltips' document, shown on the same
// host: its quads are the recorded ones.
namespace Client::GameGui
{
namespace
{
using Tests::DrawnHud;
using Tests::DrawnVertex;
using Tests::HudLayer;
using Tests::HudState;
using Tests::RecordedCase;

std::filesystem::path NoticesData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "hud-notices" / name;
}

std::string Key(Core::PixelSize screen, std::string_view name)
{
    return std::format("{} {}x{}", name, screen.width, screen.height);
}

// The leftmost and rightmost x of the text's quads (textured) or of the strips' (not).
std::pair<float, float> EndsOf(const std::vector<DrawnVertex>& vertices, bool text)
{
    std::pair<float, float> ends{1.0e9f, -1.0e9f};
    for (const DrawnVertex& vertex : vertices)
    {
        if (vertex.texture.empty() == text)
            continue;
        const float x = std::bit_cast<float>(vertex.bits[0]);
        ends = {std::min(ends.first, x), std::max(ends.second, x)};
    }
    return ends;
}

class Season1HudNoticesTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::HudNoticeArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(NoticesData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_quads.empty());
        for (const std::string& line : Tests::ReadLines(NoticesData("after.txt")))
            m_afters.emplace(line.substr(0, line.find(' ', line.find(' ') + 1)), line);
    }

    const RecordedCase& Recorded(Core::PixelSize screen, std::string_view name)
    {
        const auto found = m_quads.find(Key(screen, name));
        EXPECT_NE(found, m_quads.end()) << Key(screen, name);
        static const RecordedCase None;
        return found != m_quads.end() ? found->second : None;
    }

    // The status help's box as the tooltips' documents draw it, into `box`.
    static void DrawTheBoxInto(Tests::HudScene& scene, Tests::HudNoticeDocuments& notices, TooltipWindows& tooltips,
                               std::vector<DrawnVertex>& box)
    {
        scene.tooltips.show = [&](const Ui::TooltipView& view, const Render::CanvasTransform& on)
        {
            Tests::NoteTheTooltipTexts(scene.tap, view);
            tooltips.Show(view, on);
            // The host's list: a mesh is released into the list it was drawn with.
            Render::GuiDrawList& list = notices.documents.list;
            list.ClearCommands();
            tooltips.Draw(view.source, on, list);
            // The last frame's box, as the batch holds the last frame.
            box = Tests::TooltipVertices(list, notices.documents.store);
        };
    }

    void ExpectTheState(const HudState& state, Core::PixelSize screen, Tests::HudNoticeDocuments& notices,
                        TooltipWindows& tooltips)
    {
        const std::string key = Key(screen, state.name);
        SCOPED_TRACE(key);
        std::vector<DrawnVertex> box;
        const DrawnHud one = Tests::DrawnHudState(state, screen, m_data,
                                                  [&](Tests::HudScene& scene)
                                                  {
                                                      notices.Install(scene, *m_art);
                                                      DrawTheBoxInto(scene, notices, tooltips, box);
                                                  });
        const RecordedCase& recorded = Recorded(screen, state.name);
        EXPECT_TRUE(one.drawn.vertices.empty());
        if (state.layer == HudLayer::StatusHelp)
        {
            // The box in the tooltips' document, the icons in theirs.
            Tests::ExpectTheSameVertices(box, recorded.vertices);
            const std::string_view icons = state.percent == 100 ? "icons-all" : "icons-all-75";
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(notices.drawn, Recorded(screen, icons).vertices);
        }
        else
        {
            EXPECT_TRUE(box.empty());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(notices.drawn, recorded.vertices);
        }
        EXPECT_EQ(one.drawn.handOff, recorded.handOff);
        // The after line holds every drawn text's bytes, the documents' as they read them from the view.
        const std::string after = std::format("{} {}", key, one.after);
        // The open trade's texts are its own document's (test_season1_trade), and this scene opens no document for it.
        if (state.name == "durability-trade-open")
        {
            const auto withoutTheTexts = [](std::string_view line) { return line.substr(0, line.rfind(" texts[")); };
            EXPECT_EQ(withoutTheTexts(after), withoutTheTexts(m_afters[key]));
            EXPECT_TRUE(after.ends_with(" texts[]")) << after;
        }
        else
            EXPECT_EQ(after, m_afters[key]);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, std::string> m_afters;
};

// Every state at both sizes: the same vertices, colours and blends as the ported drawing, and the batch and the frame
// left as it left them for the next piece.
TEST_F(Season1HudNoticesTest, EachLayerDrawsAsThePortedNotices)
{
    for (const Core::PixelSize screen : Tests::HudScreens)
    {
        Tests::HudNoticeDocuments notices(screen);
        ASSERT_TRUE(notices.Opened());
        const auto tooltips = notices.documents.OpenWindows<TooltipWindows>();
        ASSERT_NE(tooltips, nullptr);
        for (const HudState& state : Tests::HudNoticeStates())
            ExpectTheState(state, screen, notices, *tooltips);
        Tests::ExpectNoWarning(notices.documents.sink);
    }
}

// A banner wider than the screen, scrolled so that the screen clips both its ends: the document's quads against the
// ported drawing's (support/PortedSlides), which no recorded state holds.
TEST_F(Season1HudNoticesTest, ALongBannerClippedAtBothEndsDrawsAsThePortedOne)
{
    for (const Core::PixelSize screen : Tests::HudScreens)
    {
        Tests::HudNoticeDocuments notices(screen);
        ASSERT_TRUE(notices.Opened());
        for (const HudState& state : Tests::LongBannerStates())
        {
            SCOPED_TRACE(Key(screen, state.name));
            Ui::SlidesView shown;
            const DrawnHud ported =
                Tests::DrawnHudState(state, screen, m_data,
                                     [&shown](Tests::HudScene& scene)
                                     {
                                         scene.slides.show = [&shown, &scene](const Ui::SlidesView& view)
                                         {
                                             shown = view;
                                             Tests::DrawThePortedSlides(view, scene);
                                         };
                                     });
            // The text starts off the banner's left edge and fills it up to its right one or the screen's: both ends
            // are cut.
            ASSERT_EQ(shown.queues.size(), 1U);
            EXPECT_LT(shown.queues[0].clipLeft, 0);
            const std::pair<float, float> letters = EndsOf(ported.drawn.vertices, true);
            const std::pair<float, float> band = EndsOf(ported.drawn.vertices, false);
            EXPECT_EQ(letters.first, band.first);
            EXPECT_EQ(letters.second, std::min(band.second, static_cast<float>(screen.width)));

            const DrawnHud one = Tests::DrawnHudState(state, screen, m_data, [this, &notices](Tests::HudScene& scene)
                                                      { notices.Install(scene, *m_art); });
            EXPECT_TRUE(one.drawn.vertices.empty());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(notices.drawn, ported.drawn.vertices);
            EXPECT_EQ(one.drawn.handOff, ported.drawn.handOff);
            EXPECT_EQ(one.after, ported.after);
        }
        Tests::ExpectNoWarning(notices.documents.sink);
    }
}

// 0x42a735: the zone `icon` of each slot is the rectangle the ported hover compared the mouse with.
TEST_F(Season1HudNoticesTest, TheIconZonesAreTheHoverRectangles)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HudNoticeDocuments notices(Screen);
    ASSERT_TRUE(notices.Opened());
    Hud::HeroNoticesView view;
    for (int slot = 0; slot < 8; ++slot)
        view.icons.push_back({.left = 180 + 25 * slot, .atlas = Hud::SkillAtlas, .cell = slot, .hovered = false});
    notices.windows->Show(Hud::HeroNoticeLayer::Icons, view, Render::Color{},
                          Render::ScreenLayout::For(Screen).Transform(Render::Canvas::LeftTop));
    for (int slot = 0; slot < 8; ++slot)
    {
        const std::optional<Hud::StatusIconBox> box = notices.windows->IconBox(slot);
        ASSERT_TRUE(box.has_value()) << slot;
        const auto left = static_cast<float>(180 + 25 * slot);
        EXPECT_EQ(box->left, left);
        EXPECT_EQ(box->top, 1.0f);
        EXPECT_EQ(box->right, left + 20.0f);
        EXPECT_EQ(box->bottom, 25.0f);
    }
    EXPECT_FALSE(notices.windows->IconBox(8).has_value());
}

// The ammo's, the helper's and the summon's texts, each read back from its document in draw order: two of the same
// length swapped in avisos-heroe.rml would draw the same quads with the fake letters.
TEST_F(Season1HudNoticesTest, TheWarningsDocumentDrawsEachTextAtItsPlace)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::SkinDocuments documents(Screen, Tests::CodedLettersFor);
    const auto windows = documents.OpenWindows<GameGui::HeroNoticeWindows>();
    ASSERT_NE(windows, nullptr);
    Hud::HeroNoticesView view;
    view.ammo.push_back({.left = 500, .top = 4, .text = "Flechas"});
    view.ammo.push_back({.left = 500, .top = 20, .text = "Virotes"});
    view.helper = {.shown = true, .end = 600, .top = 4, .text = "Guardia", .gaugeLeft = 550.0f, .gaugeTop = 16.0f};
    view.summon = {.shown = true, .end = 500, .top = 4, .text = "Criatur", .gaugeLeft = 450.0f, .gaugeTop = 16.0f};
    view.colours = {.text = 0xffffffffu, .background = 0u};
    const Render::CanvasTransform on = Render::ScreenLayout::For(Screen).Transform(Render::Canvas::RightTop);

    windows->Show(Hud::HeroNoticeLayer::Warnings, view, Render::Color{}, on);
    windows->Draw(Hud::HeroNoticeLayer::Warnings, on, documents.list);

    EXPECT_EQ(Tests::DecodedGuiTexts(documents.list, documents.store),
              (std::vector<std::string>{"Flechas", "Virotes", "Guardia", "Criatur"}));
}

// The icons and the texts take the colour the batch holds where they draw (health bars leave their gauge's).
TEST_F(Season1HudNoticesTest, TheInkTintsTheIconsAndTheCounts)
{
    constexpr Core::PixelSize Screen{1024, 768};
    Tests::HudNoticeDocuments notices(Screen);
    ASSERT_TRUE(notices.Opened());
    const auto layout = Render::ScreenLayout::For(Screen);
    const Render::Color ink{0.0f, 0.5f, 0.25f, 1.0f};
    Hud::HeroNoticesView view;
    view.icons.push_back({.left = 180, .atlas = Hud::StatusAtlas, .cell = 0, .hovered = false});
    view.ammo.push_back({.left = 500, .top = 4, .text = "Flechas"});
    view.colours = {.text = 0xffffffffu, .background = 0u};
    const auto check = [&](Hud::HeroNoticeLayer layer, Render::Canvas canvas)
    {
        const Render::CanvasTransform on = layout.Transform(canvas);
        notices.windows->Show(layer, view, ink, on);
        notices.documents.list.ClearCommands();
        notices.windows->Draw(layer, on, notices.documents.list);
        const auto drawn = Tests::GuiVertices(notices.documents.list, notices.documents.store, *m_art);
        ASSERT_FALSE(drawn.empty());
        for (const DrawnVertex& vertex : drawn)
        {
            EXPECT_EQ(vertex.color, (std::array<std::uint32_t, 4>{std::bit_cast<std::uint32_t>(ink.red),
                                                                  std::bit_cast<std::uint32_t>(ink.green),
                                                                  std::bit_cast<std::uint32_t>(ink.blue),
                                                                  std::bit_cast<std::uint32_t>(ink.alpha)}));
        }
    };
    check(Hud::HeroNoticeLayer::Icons, Render::Canvas::LeftTop);
    check(Hud::HeroNoticeLayer::Warnings, Render::Canvas::RightTop);
}
} // namespace
} // namespace Client::GameGui
