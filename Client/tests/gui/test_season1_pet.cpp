#include "Core/PixelSize.h"
#include "Gui/PetWindows.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/PetDocuments.h"
#include "support/PortedBar.h"
#include "support/ScopedInterfaceScale.h"
#include "support/CharacterScenes.h"
#include "support/FontRecord.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <bit>
#include <cstddef>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// season1's pet window and raven label against the ported drawing (character Task 8): each recorded state, drawn by the
// HUD's function with the documents' port, gives the quads the ported drawing gave, with the colors, the art and the
// blends, and leaves the batch as it did, as recorded before the drawing was deleted (data/pet/quads.txt and
// handoff.txt); the window lies where the game stood it with the layout the step had.
namespace Client::GameGui
{
namespace
{
using Pets::PetLayer;
using Tests::CharacterScene;
using Tests::FamilyState;
using Tests::RecordedCase;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr Core::PixelSize Hd900{1600, 900};

std::filesystem::path PetData(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "pet" / name;
}

class Season1PetTest : public Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, Tests::PetArtSlots);
        ASSERT_FALSE(HasFailure());
        for (RecordedCase& recorded : Tests::ReadRecordedCases(PetData("quads.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_quads.emplace(std::move(key), std::move(recorded));
        }
        for (RecordedCase& recorded : Tests::ReadRecordedCases(PetData("handoff.txt")))
        {
            std::string key = Key(recorded.screen, recorded.name);
            m_handOffs.emplace(std::move(key), recorded.handOff);
        }
        ASSERT_FALSE(m_quads.empty());
    }

    static std::string Key(Core::PixelSize screen, std::string_view name)
    {
        return std::format("{}x{} {}", screen.width, screen.height, name);
    }

    void ExpectTheStatesOn(Core::PixelSize screen)
    {
        for (const FamilyState& state : Tests::PetStates())
        {
            const std::string key = Key(screen, std::format("{} pet", state.name));
            SCOPED_TRACE(key);
            const Tests::ScopedInterfaceScale scale(state.interfacePercent);
            Tests::PetWindowsRig windows(screen);
            ASSERT_NE(windows.pet, nullptr);
            CharacterScene scene(m_data);
            const auto drawn = Tests::DrawThePetState(scene, state, screen, windows.Ports());
            ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
            const auto quads = m_quads.find(key);
            const auto handOff = m_handOffs.find(key);
            ASSERT_NE(quads, m_quads.end());
            ASSERT_NE(handOff, m_handOffs.end());
            Tests::ExpectTheSameVerticesAsTheRecordedTexts(
                Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art), quads->second.vertices);
            EXPECT_EQ(Tests::HandOffOf(scene.sprites), handOff->second);
            EXPECT_TRUE(scene.sprites.Vertices().empty());
            Tests::ExpectNoWarning(windows.documents.sink);
        }
    }

    // The view the HUD fills for `state` (the same for both layers).
    Pets::PetView ViewOf(const FamilyState& state, Core::PixelSize screen) const
    {
        Pets::PetView seen;
        const Pets::PetPorts ports{.show = [&seen](PetLayer, const Pets::PetView& view)
                                   {
                                       seen = view;
                                       return std::optional<Kernel::PetLayout>();
                                   }};
        CharacterScene scene(m_data);
        const auto drawn = Tests::DrawThePetState(scene, state, screen, ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    // In every state, the corner (260, 0) and the layout the step had.
    void ExpectTheOriginalsPlace(Tests::PetWindowsRig& windows)
    {
        SCOPED_TRACE(std::format("{}x{}", windows.screen.width, windows.screen.height));
        for (const FamilyState& state : Tests::PetStates())
        {
            SCOPED_TRACE(state.name);
            const std::optional<Kernel::PetLayout> layout =
                windows.pet->Show(PetLayer::Window, ViewOf(state, windows.screen), windows.Canvas(PetLayer::Window));
            ASSERT_TRUE(layout.has_value());
            EXPECT_EQ(*layout, Kernel::PetLayout{});
        }
        Tests::ExpectNoWarning(windows.documents.sink);
    }

    Tables::GameData m_data;
    std::optional<Tests::BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_quads;
    std::map<std::string, Tests::BatchHandOff, std::less<>> m_handOffs;
};

TEST_F(Season1PetTest, EachStateDrawsAsThePortedWindowAt1024x768)
{
    ExpectTheStatesOn(Xga);
}

TEST_F(Season1PetTest, EachStateDrawsAsThePortedWindowAt1920x1080)
{
    ExpectTheStatesOn(FullHd);
}

TEST_F(Season1PetTest, TheDocumentsLayoutIsTheOriginals)
{
    for (const Core::PixelSize screen : {Xga, FullHd})
    {
        Tests::PetWindowsRig windows(screen);
        ASSERT_NE(windows.pet, nullptr);
        ExpectTheOriginalsPlace(windows);
    }
}

// The fonts the ported drawing used (0x424160 and 0x418460): views that show every text between them, each its own,
// so that each is told apart. The title is also the raven's tab.
std::vector<Pets::PetView> ViewsOfEveryText()
{
    Pets::PetView horse;
    horse.characterOpen = true;
    horse.windowOpen = true;
    horse.buttonHelp = {.shown = true, .text = "button help"};
    horse.closeHelp = {.shown = true, .text = "close help"};
    horse.title = "title";
    horse.horseName = "horse tab";
    horse.content = Pets::PetContent::Horse;
    horse.name = "horse name";
    horse.level = "level";
    horse.lines = {{.text = "line"}};

    Pets::PetView raven = horse;
    raven.tab = 1;
    raven.content = Pets::PetContent::Raven;
    raven.name = "raven name";
    raven.commandsShown = true;
    raven.commandsTitle = "commands";
    raven.commands = {"attack", "follow", "wait", "defend"};
    raven.commandHelp = 0;
    raven.commandHelpText = "command help";

    Pets::PetView none = horse;
    none.content = Pets::PetContent::NoHorse;
    none.missing = "missing";
    return {horse, raven, none};
}

TEST_F(Season1PetTest, EachTextHasThePortedWindowsFont)
{
    Tests::FontRecord fonts;
    Tests::SkinDocuments documents(Xga, fonts.Letters());
    const std::unique_ptr<PetWindows> window = documents.OpenWindows<PetWindows>();
    ASSERT_NE(window, nullptr);
    const Render::ScreenLayout layout = Render::ScreenLayout::For(Xga);
    const Render::CanvasTransform right = layout.Transform(Render::Canvas::Right);
    const Render::CanvasTransform rightTop = layout.Transform(Render::Canvas::RightTop);

    for (const Pets::PetView& view : ViewsOfEveryText())
    {
        ASSERT_TRUE(window->Show(PetLayer::Window, view, right).has_value());
        window->Draw(PetLayer::Window, right, documents.list);
    }
    Pets::PetView label;
    label.ravenShown = true;
    label.ravenName = "raven label";
    label.orderHelp = {.shown = true, .text = "order help"};
    static_cast<void>(window->Show(PetLayer::Raven, label, rightTop));
    window->Draw(PetLayer::Raven, rightTop, documents.list);

    EXPECT_EQ(fonts.Drawn(), (std::set<std::string>{
                                 "normal: button help", "normal: close help", "bold: title", "bold: horse tab",
                                 "bold: horse name", "bold: level", "bold: line", "bold: raven name", "bold: commands",
                                 "bold: attack", "bold: follow", "bold: wait", "bold: defend", "normal: command help",
                                 "bigbold: missing", "bold: raven label", "normal: order help"}));
}

TEST_F(Season1PetTest, TheLayoutFollowsAResize)
{
    Tests::PetWindowsRig windows(Xga);
    ASSERT_NE(windows.pet, nullptr);
    ExpectTheOriginalsPlace(windows);

    windows.documents.host->Resize(Hd900);
    windows.screen = Hd900;

    ExpectTheOriginalsPlace(windows);
}

TEST_F(Season1PetTest, TheLayoutFollowsAnInterfaceSize)
{
    Tests::PetWindowsRig windows(FullHd);
    ASSERT_NE(windows.pet, nullptr);
    ExpectTheOriginalsPlace(windows);

    const Tests::ScopedInterfaceScale larger(150);
    windows.documents.host->Resize(FullHd);

    ExpectTheOriginalsPlace(windows);
}

// A skin moves a zone with a rule, and a zone it hides is as if its document lacked it: the layout keeps the original's
// box.
TEST_F(Season1PetTest, ASkinWithoutAZoneKeepsTheOriginalBox)
{
    const std::vector<FamilyState> states = Tests::PetStates();
    const Pets::PetView view = ViewOf(states.front(), FullHd);
    Tests::GuiSkins hidden;
    hidden.Append("mascota.rcss", "#tab-zone-0 { display: none; } #tab-zone-1 { top: 100dp; } "
                                  "#close-zone { left: 30dp; }");
    Tests::PetWindowsRig windows(FullHd, &hidden);
    ASSERT_NE(windows.pet, nullptr);

    const std::optional<Kernel::PetLayout> layout =
        windows.pet->Show(PetLayer::Window, view, windows.Canvas(PetLayer::Window));

    ASSERT_TRUE(layout.has_value());
    EXPECT_EQ(layout->tabs[0], Kernel::PetLayout{}.tabs[0]);
    EXPECT_EQ(layout->tabs[1].top, 100);
    EXPECT_EQ(layout->close.left, 30);
    EXPECT_EQ(layout->window, Kernel::PetLayout{}.window);
}

// Every zone of season1's document moved by a rule, three units down (the window, which the others count from, three
// taller): a zone the document lacks would keep the original's box.
TEST_F(Season1PetTest, EveryZoneASkinMovesIsRead)
{
    const Pets::PetView view = ViewOf(Tests::PetStates().front(), FullHd);
    Tests::GuiSkins moved;
    moved.Append("mascota.rcss",
                 "#window { height: 436dp; } #button-zone { top: 398dp; } .tab-zone { top: 70dp; } "
                 ".chosen-zone { top: 66dp; } #close-zone { top: 398dp; } #command-zone-0 { top: 263dp; } "
                 "#command-zone-1 { top: 291dp; } #command-zone-2 { top: 319dp; } "
                 "#command-zone-3 { top: 347dp; }");
    Tests::PetWindowsRig windows(FullHd, &moved);
    ASSERT_NE(windows.pet, nullptr);
    Kernel::PetLayout expected;
    expected.window.height += 3;
    expected.button.top += 3;
    expected.close.top += 3;
    for (std::size_t tab = 0; tab < expected.tabs.size(); ++tab)
    {
        expected.tabs[tab].top += 3;
        expected.chosenTabs[tab].top += 3;
    }
    for (Kernel::LayoutBox& command : expected.commands)
        command.top += 3;

    const std::optional<Kernel::PetLayout> layout =
        windows.pet->Show(PetLayer::Window, view, windows.Canvas(PetLayer::Window));

    EXPECT_EQ(layout, expected);
}

// The label is a document of its own, on the RightTop canvas.
TEST_F(Season1PetTest, TheLabelIsLaidOutOnRightTop)
{
    const Tests::ScopedInterfaceScale smaller(75);
    Tests::PetWindowsRig windows(FullHd);
    ASSERT_NE(windows.pet, nullptr);
    Pets::PetView labelled = ViewOf(Tests::PetStates().front(), FullHd);
    labelled.ravenShown = true;
    labelled.ravenName = "Ave";
    labelled.ravenNameEnd = 565;
    labelled.ravenLeft = 515.0f;
    labelled.orderLeft = 495.0f;

    EXPECT_FALSE(windows.pet->Show(PetLayer::Raven, labelled, windows.Canvas(PetLayer::Raven)).has_value());
    windows.pet->Draw(PetLayer::Raven, windows.Canvas(PetLayer::Raven), windows.documents.list);
    const std::vector<Tests::DrawnVertex> label =
        Tests::GuiVertices(windows.documents.list, windows.documents.store, *m_art);

    ASSERT_FALSE(label.empty());
    // The RightTop canvas's row 0 is the screen's top: at 75 % the label's first rows are the screen's first (y up).
    float highest = 0.0f;
    for (const Tests::DrawnVertex& vertex : label)
        highest = std::max(highest, std::bit_cast<float>(vertex.bits[1]));
    EXPECT_GT(highest, 1080.0f - 1.6875f * 6.0f);
}
} // namespace
} // namespace Client::GameGui
