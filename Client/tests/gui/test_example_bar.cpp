#include "Gui/BarWindows.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleBar.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"

#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/SkinFiles.h"
#include "Gui/ZoneBoxes.h"
#include "Hud/BarView.h"
#include "Hud/GameHud.h"
#include "Kernel/WindowLayouts.h"
#include "Math/RoundedMath.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Ui/ChatLog.h"
#include "Ui/PanelRegistry.h"
#include "support/BarScenes.h"
#include "support/BarZoneWalk.h"
#include "support/ExampleBarZones.h"
#include "support/FakeClock.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/OriginalBarZones.h"
#include "support/RecordingSink.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The example skin's bottom bar: two documents, its own art and letters, and the bar's model and zones as season1's
// documents have them, the zones at the example's places.
namespace Client::GameGui
{
namespace
{
using Tests::OriginalBarZone;

constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize Hd{1600, 900};
// The art of season1's bar, which the example draws none of.
constexpr std::array<std::string_view, 7> Season1BarArt{
    "Menu01_new.jpg", "Menu02.jpg", "Menu03_new.jpg", "Menu_Red.jpg", "Menu_Green.jpg", "Menu_Blue.jpg", "Menu04.tga"};
// The game's atlases of skill icons, which the example draws none of either.
constexpr std::array<std::string_view, 3> GameSkillArt{"Skill.jpg", "skill2.jpg", "command.jpg"};
// Reference y from which the band of the bar starts.
constexpr float BandY = 432.0f;

Tests::SkinDocuments ExampleDocuments(Core::PixelSize screen)
{
    return Tests::SkinDocuments(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example));
}

// The files read by the window that read `document` of the example, none if no window did.
std::vector<std::string> FilesOf(const Gui::GuiHost& host, std::string_view document)
{
    const std::string path = std::format("skins/{}/{}.rml", Example, document);
    for (const Gui::GuiWindowFiles& window : host.OpenFiles())
    {
        if (std::ranges::find(window.skinFiles, path) != window.skinFiles.end())
            return window.skinFiles;
    }
    return {};
}

std::set<std::string> ArtOf(const Gui::GuiHost& host)
{
    std::set<std::string> art;
    for (const Gui::GuiWindowFiles& window : host.OpenFiles())
        art.insert(window.art.begin(), window.art.end());
    return art;
}

class ExampleBarTest : public Tests::BarSceneTest
{
protected:
    // The busy state's bar: the list open with its 25 skills and the raven's orders.
    void SetUp() override
    {
        BarSceneTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto scene = NewScene(Xga);
        Tests::TheBusyState(*scene);
        const Hud::BarPorts ports = Tests::RecordingPorts(m_layers, scene->mouse);
        const auto drawn = Hud(*scene, &ports);
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        ASSERT_EQ(m_layers.size(), 4u);
        m_view = m_layers.back().view;
        ASSERT_EQ(m_view.skillList.size(), 25u);
        ASSERT_EQ(m_view.ravenOrders.size(), 4u);
        m_zones = Tests::ExampleBarZones(m_view);
    }

    void ShowTheBar(BarWindows& windows, Core::PixelSize screen) const
    {
        for (const Tests::ShownLayer& shown : m_layers)
            windows.Show(shown.layer, shown.view, Tests::HudOf(screen));
    }

    // Each layer shown `view`, then drawn into documents.list, one layer's commands after the other.
    static void DrawTheBar(Tests::SkinDocuments& documents, BarWindows& windows, const Hud::BarView& view,
                           Core::PixelSize screen)
    {
        const Render::CanvasTransform hud = Tests::HudOf(screen);
        documents.list.ClearCommands();
        for (const Hud::BarLayer layer :
             {Hud::BarLayer::Fondo, Hud::BarLayer::Medidores, Hud::BarLayer::Barra, Hud::BarLayer::Frente})
        {
            windows.Show(layer, view, hud);
            windows.Draw(layer, hud, documents.list);
        }
    }

    // How many commands the layer draws.
    static std::size_t CommandsOf(Tests::SkinDocuments& documents, BarWindows& windows, Hud::BarLayer layer,
                                  const Hud::BarView& view)
    {
        const Render::CanvasTransform hud = Tests::HudOf(Xga);
        windows.Show(layer, view, hud);
        documents.list.ClearCommands();
        windows.Draw(layer, hud, documents.list);
        return documents.list.Commands().size();
    }

    std::vector<Tests::ShownLayer> m_layers;
    Hud::BarView m_view;
    std::vector<OriginalBarZone> m_zones;
};

// The gauges and the bar's own layer have nothing of theirs: the example draws them in its other two.
TEST_F(ExampleBarTest, TheBarIsInTwoDocuments)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    EXPECT_GT(CommandsOf(documents, *windows, Hud::BarLayer::Fondo, m_view), 0u);
    EXPECT_EQ(CommandsOf(documents, *windows, Hud::BarLayer::Medidores, m_view), 0u);
    EXPECT_EQ(CommandsOf(documents, *windows, Hud::BarLayer::Barra, m_view), 0u);
    EXPECT_GT(CommandsOf(documents, *windows, Hud::BarLayer::Frente, m_view), 0u);
    EXPECT_FALSE(FilesOf(*documents.host, "barra-fondo").empty());
    EXPECT_FALSE(FilesOf(*documents.host, "barra-frente").empty());
    ExpectNoProblem(documents.sink);
}

// Each window is of one skin whole: the example's where it has its document, season1's where not.
TEST_F(ExampleBarTest, AWindowIsTheExamplesOrSeason1s)
{
    Tests::RecordingSink sink;
    Core::Log log{sink, Core::LogLevel::Debug};
    Tests::FakeClock clock;
    Tests::FakeTextureStore store;
    const Gui::FolderSkinFiles skins{InterfaceRoot()};
    CountingTarget target;
    std::vector<std::string> texts;
    std::map<std::string, int> ems;
    const std::unique_ptr<WindowModel> options = ModelFor(OptionsWindow, target, log);
    const std::unique_ptr<WindowModel> keep = ModelFor(KeepWindow, target, log);
    auto host = Gui::GuiHost::Create(Gui::GuiServices{.textures = store,
                                                      .clock = clock,
                                                      .log = log,
                                                      .dataRoot = Tests::RepoDataDir(),
                                                      .skins = skins,
                                                      .skin = std::string(Example),
                                                      .fonts = RecordingFonts(texts),
                                                      .letters = RecordingSizedFonts(texts, ems)},
                                     FullHd);
    ASSERT_TRUE(host.HasValue()) << host.Error();

    ASSERT_TRUE(host.Value()->Open(OptionsWindow, options->Bound()).HasValue());
    ASSERT_TRUE(host.Value()->Open(KeepWindow, keep->Bound()).HasValue());

    for (const Gui::GuiWindowFiles& window : host.Value()->OpenFiles())
    {
        EXPECT_FALSE(window.fellBack);
        ASSERT_FALSE(window.skinFiles.empty());
        const std::filesystem::path document = window.skinFiles.front();
        const bool isTheExamples = std::filesystem::exists(ExampleRoot() / document.filename());
        const std::string folder = std::format("skins/{}/", isTheExamples ? Example : Gui::Season1Skin);
        EXPECT_TRUE(document.generic_string().starts_with(folder)) << document;
        EXPECT_TRUE(std::ranges::all_of(window.skinFiles,
                                        [&folder](const std::string& file) { return file.starts_with(folder); }))
            << document;
    }
    ExpectNoProblem(sink);
}

// At 1.6 pixels a unit every pixel of the band; at 1920 x 1080 and 100 % the edges and a seventh of the rest.
TEST_F(ExampleBarTest, ExampleZonesAreTheTablesRectangles)
{
    {
        Tests::SkinDocuments documents = ExampleDocuments(Xga);
        const auto windows = documents.OpenWindows<BarWindows>();
        ASSERT_NE(windows, nullptr);
        ShowTheBar(*windows, Xga);
        Tests::ExpectTheZones(documents, *windows, m_zones, Xga, [](int /*x*/, int /*y*/) { return true; });
    }
    Tests::SkinDocuments documents = ExampleDocuments(FullHd);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

TEST_F(ExampleBarTest, ExampleZonesFollowAResize)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, Xga);

    documents.host->Resize(Hd);
    Tests::ExpectTheZones(documents, *windows, m_zones, Hd, Tests::EdgesAndSomeOf(Hd, m_zones));

    const Tests::ScopedInterfaceScale larger(150);
    documents.host->Resize(FullHd);
    Tests::ExpectTheZones(documents, *windows, m_zones, FullHd, Tests::EdgesAndSomeOf(FullHd, m_zones));
}

// The game stands the potion on the zone of its slot, 20 x 20 from 2 under its corner (GameHud's QuickSlotBox).
TEST_F(ExampleBarTest, APotionStandsInTheMiddleOfItsSlot)
{
    constexpr float PotionSide = 20.0f;
    constexpr float PotionDrop = 2.0f;
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    ShowTheBar(*windows, Xga);

    for (int slot = 0; slot < 3; ++slot)
    {
        SCOPED_TRACE(slot);
        const auto zone = windows->ZoneBox(Hud::BarZone::QuickSlot, slot);
        const auto place = std::ranges::find_if(m_zones, [slot](const OriginalBarZone& each)
                                                { return each.name == "quickSlot" && each.index == slot; });
        ASSERT_TRUE(zone.has_value());
        ASSERT_NE(place, m_zones.end());
        const Kernel::LayoutBox corner = LayoutBoxOf(*zone);
        const float left = static_cast<float>(corner.left);
        const float top = static_cast<float>(corner.top) + PotionDrop;
        const Box potion{left, top, left + PotionSide, top + PotionSide};
        const Box drawn{static_cast<float>(place->left), static_cast<float>(place->top),
                        static_cast<float>(place->right), static_cast<float>(place->bottom)};
        EXPECT_NEAR(MiddleOf(potion).x, MiddleOf(drawn).x, 0.5f);
        EXPECT_NEAR(MiddleOf(potion).y, MiddleOf(drawn).y, 0.5f);
    }
}

// A box of `canvas` in the screen's pixels.
Box OnTheScreen(const Render::CanvasTransform& canvas, const Box& box)
{
    return {canvas.X(box.left), canvas.Y(box.top), canvas.X(box.right), canvas.Y(box.bottom)};
}

// The six screens and the five sizes of the interface where the skills' list is measured.
constexpr std::array<Core::PixelSize, 6> ListScreens{
    {Xga, {1280, 720}, {1280, 1024}, {1680, 1050}, FullHd, {2560, 1440}}};
constexpr std::array<int, 5> ListPercents{75, 100, 125, 150, 200};
struct ListShape
{
    std::size_t skills;
    bool ravens;
};
// Fewer than the raven's orders, half a row, a row, the first of the second one and three rows.
constexpr std::array<ListShape, 5> ListShapes{{{1, true}, {6, false}, {12, false}, {13, true}, {25, false}}};
// The world's width with none, one and two windows open, and how far down they reach.
constexpr std::array<int, 3> WorldWidths{Ui::FullWorldWidth, Ui::OnePanelWorldWidth, Ui::TwoPanelWorldWidth};
constexpr float WindowsBottom = 433.0f;

// The boxes, in the screen's pixels, that the list and the raven's orders of `view` ask the mouse for.
std::vector<Box> ListZones(const BarWindows& windows, const Hud::BarView& view, const Render::CanvasTransform& hud)
{
    std::vector<Box> cells;
    const auto take = [&](std::string_view zone, int index)
    {
        const std::optional<Gui::GuiBox> box = windows.ZoneBox(zone, index);
        ASSERT_TRUE(box.has_value()) << zone << index;
        cells.push_back(OnTheScreen(hud, {box->left, box->top, box->right, box->bottom}));
    };
    for (const Hud::BarSkill& skill : view.skillList)
        take(Hud::BarZone::SkillList, skill.slot);
    for (const Hud::BarSkill& order : view.ravenOrders)
        take(Hud::BarZone::RavenOrder, order.column);
    return cells;
}

// Over no open window, apart and whole between the screen's edge and the bar.
void ExpectTheListIsClear(const Render::ScreenLayout& layout, int windows, const std::vector<Box>& cells)
{
    const Render::CanvasTransform right = layout.Transform(Render::Canvas::Right);
    const Box windowsBox = OnTheScreen(
        right, {static_cast<float>(WorldWidths[static_cast<std::size_t>(windows)]), 0.0f, 640.0f, WindowsBottom});
    for (const Box& cell : cells)
        EXPECT_FALSE(windows > 0 && Overlap(cell, windowsBox)) << testing::PrintToString(cell);
    const Render::CanvasTransform hud = layout.Transform(Render::Canvas::Hud);
    ExpectApartInside(cells, {0.0f, 0.0f, right.X(640.0f), hud.Y(BandY)});
}

// `view` with a list of that many skills open beside that many windows.
Hud::BarView WithAListOf(Hud::BarView view, std::size_t skills, const Render::ScreenLayout& layout, int windows)
{
    view.skillShown = true;
    view.skillListOpen = true;
    view.skillList.resize(skills);
    view.ravenOrders.clear();
    for (std::size_t slot = 0; slot < skills; ++slot)
        view.skillList[slot] = {.art = std::string(Hud::SkillArt), .cell = 1, .slot = static_cast<int>(slot)};
    Hud::PlaceTheChatAndTheWorld(view, layout, Ui::ChatLogFrame{}, WorldWidths[static_cast<std::size_t>(windows)]);
    return view;
}

// Where the skins' skill icons of `documents` were drawn, in the screen's pixels.
std::vector<Box> DrawnSkillIcons(const Tests::SkinDocuments& documents, const Render::CanvasTransform& hud,
                                 Core::PixelSize screen, std::span<const Data::Textures::Texture> atlases)
{
    std::map<std::uint32_t, bool> isAnAtlas;
    std::vector<Box> icons;
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.list))
    {
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (!texture || piece.vertices.empty())
            continue;
        const auto [known, first] = isAnAtlas.try_emplace(piece.command.texture->value, false);
        if (first)
            known->second = IsOneOf(atlases, texture->texture);
        if (known->second)
            icons.push_back(OnTheScreen(hud, PieceOn(piece, hud, screen).box));
    }
    return icons;
}

// The four orders of the raven, over the list.
void GiveTheRavensOrders(Hud::BarView& view)
{
    for (int column = 0; column < 4; ++column)
        view.ravenOrders.push_back(
            {.art = std::string(Hud::CommandArt), .cell = column, .slot = 0x78 + column, .column = column});
}

// The skins' three atlases of skill icons.
std::vector<Data::Textures::Texture> SkillIconArt()
{
    std::vector<Data::Textures::Texture> art;
    for (const std::string_view file : {"habilidades.png", "habilidades-2.png", "habilidades-ordenes.png"})
    {
        if (auto png = ExampleArtOf(ExampleRoot() / file))
            art.push_back(std::move(*png));
    }
    return art;
}

// A skill of the list is chosen where it is drawn, and never where a window takes the click: with none, one and two
// windows open, on every screen and at every size of the interface.
TEST_F(ExampleBarTest, TheSkillListIsNeverOverAWindow)
{
    const std::vector<Data::Textures::Texture> atlases = SkillIconArt();
    ASSERT_EQ(atlases.size(), 3u);
    for (const Core::PixelSize screen : ListScreens)
    {
        for (const int percent : ListPercents)
        {
            const Tests::ScopedInterfaceScale scaled(percent);
            const Render::ScreenLayout layout = Render::ScreenLayout::For(screen);
            const Render::CanvasTransform hud = layout.Transform(Render::Canvas::Hud);
            Tests::SkinDocuments documents = ExampleDocuments(screen);
            const auto bar = documents.OpenWindows<BarWindows>();
            ASSERT_NE(bar, nullptr);
            for (int windows = 0; windows < 3; ++windows)
            {
                for (const auto [skills, ravens] : ListShapes)
                {
                    SCOPED_TRACE(std::format("{} x {} at {} %, {} windows, {} skills", screen.width, screen.height,
                                             percent, windows, skills));
                    Hud::BarView view = WithAListOf(m_view, skills, layout, windows);
                    if (ravens)
                        GiveTheRavensOrders(view);
                    documents.list.ClearCommands();
                    bar->Show(Hud::BarLayer::Frente, view, hud);
                    bar->Draw(Hud::BarLayer::Frente, hud, documents.list);

                    const std::vector<Box> cells = ListZones(*bar, view, hud);
                    ExpectTheListIsClear(layout, windows, cells);
                    // The hero's skill, which is drawn first, and one icon inside each zone.
                    const std::vector<Box> icons = DrawnSkillIcons(documents, hud, screen, atlases);
                    ASSERT_EQ(icons.size(), cells.size() + 1);
                    for (std::size_t cell = 0; cell < cells.size(); ++cell)
                        EXPECT_EQ(std::ranges::count_if(icons.begin() + 1, icons.end(), [&](const Box& icon)
                                                        { return IsInside(icon, cells[cell], 0.0f); }),
                                  1)
                            << cell;
                    if (HasFailure())
                        return;
                }
            }
        }
    }
}

// In rows of 12 from the bottom up, each in the middle over the hero's skill, and the raven's orders over the last; and
// higher while the chat's field is open, which covers the lowest one's place. The hero's skill's tooltip hangs from the
// highest row.
TEST_F(ExampleBarTest, TheSkillListIsInRowsOverTheHerosSkill)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    Hud::BarView view = WithAListOf(m_view, 13, Render::ScreenLayout::For(Xga), 0);
    view.ravenOrders.resize(1);
    view.ravenOrders.front() = {.art = std::string(Hud::CommandArt), .slot = 0x78, .column = 0};
    const auto cornerOf = [&](std::string_view zone, int index)
    {
        const std::optional<Gui::GuiBox> box = windows->ZoneBox(zone, index);
        return box ? glm::vec2(box->left, box->top) : glm::vec2(-1.0f);
    };

    for (const bool chatFieldOpen : {false, true})
    {
        SCOPED_TRACE(chatFieldOpen);
        const float low = chatFieldOpen ? 366.0f : 388.0f;
        view.chatFieldOpen = chatFieldOpen;
        DrawTheBar(documents, *windows, view, Xga);
        EXPECT_EQ(cornerOf(Hud::BarZone::SkillList, view.skillList[0].slot), glm::vec2(92.0f, low));
        EXPECT_EQ(cornerOf(Hud::BarZone::SkillList, view.skillList[11].slot), glm::vec2(444.0f, low));
        EXPECT_EQ(cornerOf(Hud::BarZone::SkillList, view.skillList[12].slot), glm::vec2(268.0f, low - 46.0f));
        EXPECT_EQ(cornerOf(Hud::BarZone::RavenOrder, 0), glm::vec2(220.0f, low - 92.0f));
        EXPECT_EQ(cornerOf(Hud::BarZone::SkillHelp, -1), glm::vec2(268.0f, low - 92.0f));
    }
    view.ravenOrders.clear();
    DrawTheBar(documents, *windows, view, Xga);
    EXPECT_EQ(cornerOf(Hud::BarZone::SkillHelp, -1), glm::vec2(268.0f, 366.0f - 46.0f));
    view.skillListOpen = false;
    DrawTheBar(documents, *windows, view, Xga);
    EXPECT_FALSE(windows->ZoneBox(Hud::BarZone::SkillHelp, -1).has_value());
    ExpectNoProblem(documents.sink);
}

// The textures of the commands in `list`, told apart: the skin's PNGs, pages RmlUi generated (its letters) and the
// game's art, which samples Nearest.
struct DrawnTextures
{
    std::size_t skinArt = 0;
    std::size_t pages = 0;
    std::size_t gameArt = 0;
};

DrawnTextures TexturesOf(const Render::GuiDrawList& list, const Tests::FakeTextureStore& store,
                         std::span<const Data::Textures::Texture> art)
{
    DrawnTextures drawn;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto texture = command.texture ? store.Find(*command.texture) : std::nullopt;
        if (!texture)
            continue;
        if (texture->sampling.filter == Data::Textures::Filter::Nearest)
            ++drawn.gameArt;
        else if (IsOneOf(art, texture->texture))
            ++drawn.skinArt;
        else
            ++drawn.pages;
    }
    return drawn;
}

TEST_F(ExampleBarTest, TheExampleDrawsWithItsOwnArtAndLetters)
{
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    // Every text is over the potions.
    for (const auto& [layer, hasTexts] :
         {std::pair(Hud::BarLayer::Fondo, false), std::pair(Hud::BarLayer::Frente, true)})
    {
        static_cast<void>(CommandsOf(documents, *windows, layer, m_view));
        const DrawnTextures drawn = TexturesOf(documents.list, documents.store, own);
        EXPECT_GT(drawn.skinArt, 0u);
        EXPECT_EQ(drawn.pages > 0u, hasTexts);
        EXPECT_EQ(drawn.gameArt, 0u) << "the skill icons are the skin's own";
    }
    const std::set<std::string> art = ArtOf(*documents.host);
    EXPECT_TRUE(art.contains("skins/ejemplo/panel.png"));
    for (const std::string& source : art)
    {
        for (const std::string_view bar : Season1BarArt)
            EXPECT_EQ(source.find(bar), std::string::npos) << source;
        for (const std::string_view icons : GameSkillArt)
            EXPECT_EQ(source.find(icons), std::string::npos) << source;
    }
    std::vector<std::string> files = FilesOf(*documents.host, "barra-fondo");
    const std::vector<std::string> front = FilesOf(*documents.host, "barra-frente");
    files.insert(files.end(), front.begin(), front.end());
    EXPECT_NE(std::ranges::find(files, "skins/ejemplo/letra-negrita.ttf"), files.end());
}

// The busy view with its values at their edges: a maximum of 0 (the life's missing fraction is NaN), an AG of 0 of 0,
// quick slots of 255 and an experience bar almost full.
Hud::BarView AtTheEdges(Hud::BarView view)
{
    view.life = {.value = 0, .maximum = 0, .missing = std::numeric_limits<float>::quiet_NaN(), .help = {}};
    view.mana = view.life;
    view.ag = 0;
    view.agMaximum = 0;
    view.agHeight = 0;
    view.quickSlotCounts = {255, 255, 255};
    view.experienceShown = true;
    view.experienceFraction = 0.999f;
    view.lifeNumber = 0;
    view.manaNumber = 0;
    return view;
}

TEST_F(ExampleBarTest, TheExampleTakesEdgeValuesWithoutWarnings)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    DrawTheBar(documents, *windows, AtTheEdges(m_view), Xga);
    // Each type has a name: MSVC does not read them written in the for.
    using Help = Hud::BarHelp Hud::BarView::*;
    using Orb = Hud::BarOrb Hud::BarView::*;
    for (const Help help : {&Hud::BarView::experienceHelp, &Hud::BarView::agHelp, &Hud::BarView::partyHelp,
                            &Hud::BarView::characterHelp, &Hud::BarView::inventoryHelp, &Hud::BarView::commandsHelp,
                            &Hud::BarView::guildHelp, &Hud::BarView::friendsHelp})
    {
        Hud::BarView view = AtTheEdges(m_view);
        view.*help = {.shown = true, .text = "Exp : 4294967295/4294967295"};
        DrawTheBar(documents, *windows, view, Xga);
    }
    for (const Orb orb : {&Hud::BarView::life, &Hud::BarView::mana})
    {
        Hud::BarView view = AtTheEdges(m_view);
        (view.*orb).help = {.shown = true, .text = "Vida: 0/0"};
        DrawTheBar(documents, *windows, view, Xga);
    }
    ExpectNoProblem(documents.sink);
}

// With the list closed, no raven and no help, nothing is drawn above the band.
TEST_F(ExampleBarTest, TheClosedBarLiesInItsBand)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    Hud::BarView view = AtTheEdges(m_view);
    view.skillListOpen = false;
    view.skillList.clear();
    view.ravenOrders.clear();
    view.partyOpen = true;
    view.characterOpen = true;
    view.inventoryOpen = true;
    view.commandsOpen = true;
    view.guildOpen = true;

    DrawTheBar(documents, *windows, view, Xga);

    ASSERT_FALSE(documents.list.Commands().empty());
    const float top = Tests::HudOf(Xga).Y(BandY);
    for (const Render::GuiDrawCommand& command : documents.list.Commands())
    {
        for (const Render::GuiVertex& vertex : documents.list.Vertices(command.mesh))
            EXPECT_GE(vertex.position.y + command.translation.y, top - 0.5f);
    }
}
// The example's atlases of skill icons (atlas-habilidades.py): eight cells of 80 x 112 texels a row. One cell of each.
struct SkillAtlas
{
    std::string_view art;
    std::string_view file;
    int rows = 0;
    int cell = 0;
};

constexpr int AtlasColumns = 8;
constexpr int CellWidth = 80;
constexpr int CellHeight = 112;
constexpr std::array<SkillAtlas, 3> SkillAtlases{{
    {Hud::SkillArt, "habilidades.png", 7, 41},
    {Hud::Skill2Art, "habilidades-2.png", 3, 9},
    {Hud::CommandArt, "habilidades-ordenes.png", 1, 4},
}};
constexpr std::string_view KeyShade = "sombra-tecla.png";

// `view` with one skill of `art` in each of the three places: the hero's at 268, 438.5, the list's one cell at 268, 388
// and a raven's order in the row over it, at 284, 342.
Hud::BarView WithThreeSkills(Hud::BarView view, std::string_view art, int cell, bool numbered)
{
    Hud::BarSkill skill{.art = std::string(art), .cell = cell, .number = 7, .numbered = numbered};
    view.skillShown = true;
    view.skill = skill;
    view.skillListOpen = true;
    view.skillListWidth = 1;
    view.worldRight = 640;
    view.skillList = {skill};
    skill.slot = 0x7a;
    skill.column = 2;
    view.ravenOrders = {skill};
    return view;
}

// The icons' places (20 x 28 inside their cell) and, below, the shade's (16 x 14 at 6, 18 of the cell): the hero's,
// the list's and the raven's order's.
constexpr std::array<Box, 3> IconPlaces{
    {{274.0f, 442.5f, 294.0f, 470.5f}, {274.0f, 392.0f, 294.0f, 420.0f}, {290.0f, 346.0f, 310.0f, 374.0f}}};
constexpr std::array<Box, 3> ShadePlaces{
    {{274.0f, 456.5f, 290.0f, 470.5f}, {274.0f, 406.0f, 290.0f, 420.0f}, {290.0f, 360.0f, 306.0f, 374.0f}}};

// The game's art samples Nearest.
std::vector<SkinPiece> PiecesOfTheGames(const Tests::SkinDocuments& documents)
{
    return PiecesWith(documents, [](const Data::Textures::LoadedTexture& texture)
                      { return texture.sampling.filter == Data::Textures::Filter::Nearest; });
}

// The draw order of the plain colour quad that fills `box`, none without one.
std::optional<std::size_t> PlainQuadAt(const Tests::SkinDocuments& documents, const Box& box, float tolerance)
{
    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    const std::vector<Tests::GuiPiece> drawn = Tests::PiecesOf(documents.list);
    for (std::size_t order = 0; order < drawn.size(); ++order)
    {
        const Tests::GuiPiece& piece = drawn[order];
        if (!piece.command.texture && !piece.vertices.empty() && AreNear(PieceOn(piece, hud, Xga).box, box, tolerance))
            return order;
    }
    return std::nullopt;
}

// The three places' pieces of that picture, in the places' order: the list's own is that of its cells, the ones nearer
// its middle on top.
std::vector<SkinPiece> FromTheBottomUp(const Tests::SkinDocuments& documents, std::string_view file)
{
    std::vector<SkinPiece> pieces = PiecesOfTheSkins(documents, file);
    std::ranges::sort(pieces, [](const SkinPiece& a, const SkinPiece& b) { return a.box.top > b.box.top; });
    return pieces;
}

// The atlas's cell in the icons' three places.
void ExpectTheCells(const std::vector<SkinPiece>& icons, const SkillAtlas& atlas)
{
    ASSERT_EQ(icons.size(), IconPlaces.size());
    const glm::vec2 size(AtlasColumns * CellWidth, atlas.rows * CellHeight);
    const glm::vec2 corner((atlas.cell % AtlasColumns) * CellWidth, (atlas.cell / AtlasColumns) * CellHeight);
    const glm::vec2 from = corner / size;
    const glm::vec2 to = (corner + glm::vec2(CellWidth, CellHeight)) / size;
    for (std::size_t place = 0; place < icons.size(); ++place)
    {
        SCOPED_TRACE(place);
        EXPECT_TRUE(AreNear(icons[place].box, IconPlaces[place], 0.01f)) << testing::PrintToString(icons[place].box);
        EXPECT_NEAR(icons[place].from.x, from.x, 1.0e-5f);
        EXPECT_NEAR(icons[place].from.y, from.y, 1.0e-5f);
        EXPECT_NEAR(icons[place].to.x, to.x, 1.0e-5f);
        EXPECT_NEAR(icons[place].to.y, to.y, 1.0e-5f);
    }
}

TEST_F(ExampleBarTest, TheSkillsAreDrawnFromTheSkinsAtlases)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    for (const SkillAtlas& atlas : SkillAtlases)
    {
        SCOPED_TRACE(atlas.art);
        // Late enough for the change to be no news.
        m_view.clock += 1000;
        DrawTheBar(documents, *windows, WithThreeSkills(m_view, atlas.art, atlas.cell, true), Xga);
        ExpectTheCells(FromTheBottomUp(documents, atlas.file), atlas);
        EXPECT_TRUE(PiecesOfTheGames(documents).empty());
    }
    ExpectNoProblem(documents.sink);
}

TEST_F(ExampleBarTest, ASkillWithoutAKnownAtlasDrawsNoIconAndWarnsNothing)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, "otro", 0, true), Xga);

    for (const SkillAtlas& atlas : SkillAtlases)
        EXPECT_TRUE(PiecesOfTheSkins(documents, atlas.file).empty()) << atlas.file;
    EXPECT_TRUE(PiecesOfTheGames(documents).empty());
    ExpectNoProblem(documents.sink);
}

// The number's letters are drawn after the shade and over it: the pages of the skin's letters, which are neither the
// skin's PNGs nor the game's art.
TEST_F(ExampleBarTest, ANumberedSkillHasAShadeUnderItsNumber)
{
    const std::vector<Data::Textures::Texture> own = ExampleArt();
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const float pixel = 2.0f * HalfAPixelOn(Tests::HudOf(Xga));

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, Hud::SkillArt, 0, true), Xga);
    const std::vector<SkinPiece> shades = FromTheBottomUp(documents, KeyShade);
    const std::vector<SkinPiece> icons = FromTheBottomUp(documents, SkillAtlases.front().file);
    const std::vector<SkinPiece> letters = PiecesWith(
        documents, [&own](const Data::Textures::LoadedTexture& texture)
        { return texture.sampling.filter != Data::Textures::Filter::Nearest && !IsOneOf(own, texture.texture); });

    ASSERT_EQ(shades.size(), ShadePlaces.size());
    ASSERT_EQ(icons.size(), ShadePlaces.size());
    for (std::size_t place = 0; place < shades.size(); ++place)
    {
        SCOPED_TRACE(place);
        const SkinPiece& shade = shades[place];
        EXPECT_TRUE(AreNear(shade.box, ShadePlaces[place], pixel)) << testing::PrintToString(shade.box);
        EXPECT_LT(icons[place].order, shade.order);
        EXPECT_TRUE(std::ranges::any_of(letters, [&shade](const SkinPiece& text)
                                        { return text.order > shade.order && Overlap(text.box, shade.box); }));
    }
    ExpectNoProblem(documents.sink);
}

// `view` with its three skills unusable and halfway through their delay.
Hud::BarView Waiting(Hud::BarView view)
{
    for (Hud::BarSkill* skill : {&view.skill, &view.skillList.front(), &view.ravenOrders.front()})
    {
        skill->unusable = true;
        skill->delay = 0.5f;
    }
    return view;
}

// The lower halves of the icons' places, which a delay of a half still covers.
constexpr std::array<Box, 3> DelayPlaces{
    {{274.0f, 456.5f, 294.0f, 470.5f}, {274.0f, 406.0f, 294.0f, 420.0f}, {290.0f, 360.0f, 310.0f, 374.0f}}};

// The shade lies on the painting and under what says whether the skill is ready: the red veil and the delay.
TEST_F(ExampleBarTest, TheShadeDoesNotHideTheVeilNorTheDelay)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);
    const float pixel = 2.0f * HalfAPixelOn(Tests::HudOf(Xga));

    DrawTheBar(documents, *windows, Waiting(WithThreeSkills(m_view, Hud::SkillArt, 0, true)), Xga);
    const std::vector<SkinPiece> shades = FromTheBottomUp(documents, KeyShade);
    const std::vector<SkinPiece> icons = FromTheBottomUp(documents, SkillAtlases.front().file);

    ASSERT_EQ(shades.size(), ShadePlaces.size());
    ASSERT_EQ(icons.size(), ShadePlaces.size());
    for (std::size_t place = 0; place < shades.size(); ++place)
    {
        SCOPED_TRACE(place);
        const auto veil = PlainQuadAt(documents, IconPlaces[place], pixel);
        const auto delay = PlainQuadAt(documents, DelayPlaces[place], pixel);
        ASSERT_TRUE(veil.has_value());
        ASSERT_TRUE(delay.has_value());
        EXPECT_LT(icons[place].order, shades[place].order);
        EXPECT_LT(shades[place].order, *veil);
        EXPECT_LT(shades[place].order, *delay);
    }
    ExpectNoProblem(documents.sink);
}

TEST_F(ExampleBarTest, ASkillWithoutANumberHasNoShade)
{
    Tests::SkinDocuments documents = ExampleDocuments(Xga);
    const auto windows = documents.OpenWindows<BarWindows>();
    ASSERT_NE(windows, nullptr);

    DrawTheBar(documents, *windows, WithThreeSkills(m_view, Hud::SkillArt, 0, false), Xga);

    EXPECT_EQ(PiecesOfTheSkins(documents, SkillAtlases.front().file).size(), IconPlaces.size());
    EXPECT_TRUE(PiecesOfTheSkins(documents, KeyShade).empty());
    ExpectNoProblem(documents.sink);
}

// Whether the atlas's cell at `corner` is painted all over or transparent all over.
bool IsWholeOrEmpty(const Data::Textures::Texture& atlas, int left, int top)
{
    constexpr std::size_t Channels = 4;
    const auto alphaAt = [&atlas](int x, int y)
    { return atlas.pixels[(static_cast<std::size_t>(y * atlas.width + x) * Channels) + Channels - 1]; };
    const std::uint8_t first = alphaAt(left, top);
    for (int y = top; y < top + CellHeight; ++y)
    {
        for (int x = left; x < left + CellWidth; ++x)
        {
            if (alphaAt(x, y) != first)
                return false;
        }
    }
    return first == 0 || first == 255;
}

// A wrong atlas fails here and not in the game: the size its cells need, each cell painted or transparent.
TEST(ExampleSkillArtTest, TheAtlasesHoldTheirCells)
{
    for (const SkillAtlas& atlas : SkillAtlases)
    {
        SCOPED_TRACE(atlas.file);
        const auto png = ExampleArtOf(ExampleRoot() / atlas.file);
        ASSERT_TRUE(png.has_value());
        ASSERT_EQ(png->width, AtlasColumns * CellWidth);
        ASSERT_EQ(png->height, atlas.rows * CellHeight);
        for (int cell = 0; cell < atlas.rows * AtlasColumns; ++cell)
        {
            EXPECT_TRUE(IsWholeOrEmpty(*png, (cell % AtlasColumns) * CellWidth, (cell / AtlasColumns) * CellHeight))
                << cell;
        }
    }
    const auto shade = ExampleArtOf(ExampleRoot() / KeyShade);
    ASSERT_TRUE(shade.has_value());
    EXPECT_EQ(shade->width, 64);
    EXPECT_EQ(shade->height, 56);
}

// A line of the hero's: its fill's picture, the place that a full one takes and the row of its name and its numbers.
struct Line
{
    std::string_view file;
    Box box;
    Box row;
};

constexpr std::string_view Channel = "linea-canal.png";
constexpr std::string_view PoisonedLife = "linea-veneno.png";
constexpr std::array<Line, 3> Lines{{
    {"linea-vida.png", {60.0f, 444.0f, 244.0f, 447.5f}, {60.0f, 434.25f, 244.0f, 444.25f}},
    {"linea-mana.png", {60.0f, 458.5f, 244.0f, 462.0f}, {60.0f, 448.75f, 244.0f, 458.75f}},
    {"linea-ag.png", {60.0f, 473.0f, 244.0f, 476.5f}, {60.0f, 463.25f, 244.0f, 473.25f}},
}};
// What a value above 0 draws at least: the round ends of a line.
constexpr float LeastLine = 3.5f;

// The ring of experience.
constexpr std::string_view RingGold = "circulo-oro.png";
constexpr Box RingPlace{10.0f, 435.0f, 52.0f, 477.0f};

// The three lines at `value` of `maximum`.
Hud::BarView LinesAt(Hud::BarView view, int value, int maximum)
{
    view.life.value = value;
    view.life.maximum = maximum;
    view.mana.value = value;
    view.mana.maximum = maximum;
    view.ag = value;
    view.agMaximum = maximum;
    view.poisoned = false;
    return view;
}

class ExampleHeroTest : public ExampleBarTest
{
protected:
    void SetUp() override
    {
        ExampleBarTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        ASSERT_NO_FATAL_FAILURE(Open(Xga));
    }

    // The bar's documents anew, on `screen`.
    void Open(Core::PixelSize screen)
    {
        m_screen = screen;
        m_windows.reset();
        m_documents.reset();
        // Built in place: a SkinDocuments is not to be moved.
        m_documents = std::make_unique<Tests::SkinDocuments>(screen, Tests::SkinDocuments::FakeLetters, nullptr,
                                                             std::string(Example));
        m_windows = m_documents->OpenWindows<BarWindows>();
        ASSERT_NE(m_windows, nullptr);
        m_pixel = 2.0f * HalfAPixelOn(Tests::HudOf(screen));
    }

    // `view` as it is once nothing of the bar moves: a second after the last one, which settles the gauges.
    void Draw(Hud::BarView view)
    {
        view.clock = (m_clock += 1000);
        DrawTheBar(*m_documents, *m_windows, view, m_screen);
    }

    // The boxes of the pictures of `file`, those with no width and the clear ones left out.
    [[nodiscard]] std::vector<Box> BoxesOf(std::string_view file) const
    {
        std::vector<Box> boxes;
        for (const SkinPiece& piece : PiecesOfTheSkins(*m_documents, file, m_screen))
        {
            if (!IsEmpty(piece.box) && piece.color.a > 0.0f)
                boxes.push_back(piece.box);
        }
        return boxes;
    }

    // One picture of `file`, at `box`.
    void ExpectOneAt(std::string_view file, const Box& box) const
    {
        const std::vector<Box> drawn = BoxesOf(file);
        ASSERT_EQ(drawn.size(), 1u) << file;
        EXPECT_TRUE(AreNear(drawn.front(), box, m_pixel)) << file << " " << testing::PrintToString(drawn.front());
    }

    // The texts drawn with their middle in `box`.
    [[nodiscard]] std::vector<DrawnPiece> TextsIn(const Box& box) const
    {
        return GameGui::TextsIn(ReadTheList(*m_documents, Tests::HudOf(m_screen), {}, m_art), box);
    }

    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Core::PixelSize m_screen = Xga;
    std::unique_ptr<Tests::SkinDocuments> m_documents;
    std::unique_ptr<BarWindows> m_windows;
    float m_pixel = 0.0f;
    std::uint32_t m_clock = 0;
};

// `line` up to `value` of `maximum`.
Box LineUpTo(const Line& line, int value, int maximum)
{
    const float width = line.box.Width() * static_cast<float>(value) / static_cast<float>(maximum);
    return {line.box.left, line.box.top, line.box.left + std::max(width, LeastLine), line.box.bottom};
}

TEST_F(ExampleHeroTest, ALineEndsAtItsValueAndTheLeastIsSeen)
{
    constexpr int Most = 65535;
    for (const int value : {1, Most / 20, Most / 2, Most})
    {
        SCOPED_TRACE(value);
        Draw(LinesAt(m_view, value, Most));

        for (const Line& line : Lines)
            ExpectOneAt(line.file, LineUpTo(line, value, Most));
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleHeroTest, WithoutAValueOrAMaximumOnlyTheChannelsAreDrawn)
{
    for (const auto& [value, maximum] : {std::pair(0, 604), std::pair(0, 0), std::pair(1, 0)})
    {
        for (const bool poisoned : {false, true})
        {
            SCOPED_TRACE(std::format("{} of {}, poisoned {}", value, maximum, poisoned));
            Hud::BarView view = LinesAt(m_view, value, maximum);
            view.poisoned = poisoned;
            Draw(view);

            for (const Line& line : Lines)
                EXPECT_TRUE(BoxesOf(line.file).empty()) << line.file;
            EXPECT_TRUE(BoxesOf(PoisonedLife).empty());
            const std::vector<Box> channels = BoxesOf(Channel);
            for (const Line& line : Lines)
            {
                EXPECT_TRUE(std::ranges::any_of(channels, [this, &line](const Box& channel)
                                                { return AreNear(channel, line.box, m_pixel); }))
                    << line.file;
            }
        }
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleHeroTest, PoisonTurnsTheLifesLineGreenAndNoOther)
{
    using namespace std::chrono_literals;
    constexpr int Value = 1204;
    constexpr int Most = 3512;
    Hud::BarView view = LinesAt(m_view, Value, Most);
    Draw(view);
    EXPECT_TRUE(BoxesOf(PoisonedLife).empty());

    view.poisoned = true;
    for (int frame = 0; frame < 5; ++frame)
    {
        Draw(view);
        m_documents->clock.Advance(100ms);
    }

    // The green covers the red.
    const std::vector<SkinPiece> green = PiecesOfTheSkins(*m_documents, PoisonedLife, m_screen);
    const std::vector<SkinPiece> red = PiecesOfTheSkins(*m_documents, Lines[0].file, m_screen);
    ASSERT_EQ(green.size(), 1u);
    ASSERT_EQ(red.size(), 1u);
    EXPECT_GT(green[0].order, red[0].order);
    EXPECT_EQ(green[0].color.a, 1.0f);
    ExpectOneAt(PoisonedLife, LineUpTo(Lines[0], Value, Most));
    ExpectOneAt(Lines[1].file, LineUpTo(Lines[1], Value, Most));
    ExpectOneAt(Lines[2].file, LineUpTo(Lines[2], Value, Most));
    ExpectNoProblem(m_documents->sink);
}

// Each row has its name from the line's start and its numbers up to the line's end, however long, apart, and none
// reaches its line or the row over it.
TEST_F(ExampleHeroTest, TheNumbersEndWhereTheirLineDoes)
{
    // A digit's own room at its side.
    constexpr float Side = 1.0f;
    for (const Core::PixelSize screen : ListScreens)
    {
        ASSERT_NO_FATAL_FAILURE(Open(screen));
        for (const auto& [value, maximum] : {std::pair(0, 1), std::pair(410, 604), std::pair(65535, 65535)})
        {
            SCOPED_TRACE(std::format("{} x {}: {} / {}", screen.width, screen.height, value, maximum));
            Draw(LinesAt(m_view, value, maximum));

            for (const Line& line : Lines)
            {
                SCOPED_TRACE(line.file);
                const std::vector<DrawnPiece> texts = TextsIn(line.row);
                ASSERT_GE(texts.size(), 2u);
                const auto last =
                    std::ranges::max_element(texts, {}, [](const DrawnPiece& text) { return text.box.right; });
                const auto first =
                    std::ranges::min_element(texts, {}, [](const DrawnPiece& text) { return text.box.left; });
                EXPECT_NEAR(last->box.right, line.row.right, Side + m_pixel);
                EXPECT_NEAR(first->box.left, line.row.left, Side + m_pixel);
                for (const DrawnPiece& text : texts)
                    EXPECT_TRUE(IsInside(text.box, line.row, Side)) << testing::PrintToString(text.box);
                float numbersStart = line.row.right;
                for (const DrawnPiece& text : texts)
                {
                    if (text.box.left > first->box.right)
                        numbersStart = std::min(numbersStart, text.box.left);
                }
                EXPECT_LT(numbersStart, line.row.right);
                EXPECT_GT(numbersStart, first->box.right + 10.0f);
            }
        }
    }
}

// Whether the ring's gold covers `degrees` clockwise from its top, as its mesh cuts the picture.
bool IsTheRingGoldAt(const Tests::SkinDocuments& documents, const Data::Textures::Texture& gold, float degrees)
{
    constexpr float Pi = 3.14159265f;
    // In the middle of the ring's band.
    constexpr float Radius = 18.0f;
    const Render::CanvasTransform hud = Tests::HudOf(Xga);
    const float turn = degrees * Pi / 180.0f;
    const glm::vec2 middle = MiddleOf(RingPlace);
    const glm::vec2 point(hud.X(middle.x + Radius * Math::RoundedSin(turn)),
                          hud.Y(middle.y - Radius * Math::RoundedCos(turn)));
    const auto side = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& p)
    { return ((b.x - a.x) * (p.y - a.y)) - ((b.y - a.y) * (p.x - a.x)); };
    for (const Tests::GuiPiece& piece : Tests::PiecesOf(documents.list))
    {
        const auto texture = piece.command.texture ? documents.store.Find(*piece.command.texture) : std::nullopt;
        if (!texture || !IsThePicture(texture->texture, gold))
            continue;
        for (std::size_t index = 0; index + 2 < piece.indices.size(); index += 3)
        {
            const auto corner = [&piece, index](std::size_t of)
            { return piece.vertices[piece.indices[index + of]].position + piece.command.translation; };
            const std::array<float, 3> sides{side(corner(0), corner(1), point), side(corner(1), corner(2), point),
                                             side(corner(2), corner(0), point)};
            if (std::ranges::all_of(sides, [](float each) { return each > 0.0f; }) ||
                std::ranges::all_of(sides, [](float each) { return each < 0.0f; }))
                return true;
        }
    }
    return false;
}

// A whole part is 36 degrees, 30 of them painted with 3 of air at each side: the gold ends inside its part's paint, at
// the fraction of it that is done, and the parts after it are dark.
TEST_F(ExampleHeroTest, TheRingsGoldFollowsTheExperience)
{
    constexpr float PartDegrees = 36.0f;
    constexpr float Air = 3.0f;
    constexpr float Painted = 30.0f;
    constexpr float Near = 0.6f;
    const auto gold = ExampleArtOf(ExampleRoot() / RingGold);
    ASSERT_TRUE(gold.has_value());
    for (const int parts : {0, 3, 6, 9})
    {
        for (const float fraction : {0.1f, 0.5f, 0.999f})
        {
            SCOPED_TRACE(std::format("{} parts and {}", parts, fraction));
            Hud::BarView view = m_view;
            view.experienceShown = true;
            view.experiencePhase = parts;
            view.experienceFraction = fraction;
            Draw(view);

            const float end = static_cast<float>(parts) * PartDegrees + Air + Painted * fraction;
            EXPECT_TRUE(IsTheRingGoldAt(*m_documents, *gold, end - Near));
            EXPECT_FALSE(IsTheRingGoldAt(*m_documents, *gold, end + Near));
            EXPECT_FALSE(IsTheRingGoldAt(*m_documents, *gold, 359.0f));
            for (int part = 0; part < 10; ++part)
            {
                const float middle = (static_cast<float>(part) + 0.5f) * PartDegrees;
                if (part != parts)
                {
                    EXPECT_EQ(IsTheRingGoldAt(*m_documents, *gold, middle), part < parts) << part;
                }
            }
        }
    }
    ExpectNoProblem(m_documents->sink);
}

// Where a part ends the game says that it is whole and a fraction of 1 (GameHud.cpp, FillTheExperience).
TEST_F(ExampleHeroTest, WhenAPartIsJustDoneTheNextOneIsDark)
{
    const auto gold = ExampleArtOf(ExampleRoot() / RingGold);
    ASSERT_TRUE(gold.has_value());
    for (const int parts : {1, 3, 9})
    {
        SCOPED_TRACE(parts);
        Hud::BarView view = m_view;
        view.experienceShown = true;
        view.experiencePhase = parts;
        view.experienceFraction = 1.0f;
        Draw(view);
        for (int part = 0; part < 10; ++part)
        {
            const float middle = (static_cast<float>(part) + 0.5f) * 36.0f;
            EXPECT_EQ(IsTheRingGoldAt(*m_documents, *gold, middle), part < parts) << part;
        }
    }
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleHeroTest, AWholeRingIsGoldAndWithoutALevelThereIsNone)
{
    const auto gold = ExampleArtOf(ExampleRoot() / RingGold);
    ASSERT_TRUE(gold.has_value());
    Hud::BarView view = m_view;
    view.experienceShown = true;
    view.experiencePhase = 10;
    view.experienceFraction = 1.0f;
    Draw(view);
    for (float degrees = 1.0f; degrees < 360.0f; degrees += 10.0f)
        EXPECT_TRUE(IsTheRingGoldAt(*m_documents, *gold, degrees)) << degrees;

    view.experienceShown = false;
    Draw(view);
    EXPECT_TRUE(BoxesOf(RingGold).empty());
    ExpectNoProblem(m_documents->sink);
}

// In the middle of the ring, whatever the experience is: the hero's level and, under it, how much of it is done.
TEST_F(ExampleHeroTest, TheLevelAndItsPercentAreInsideTheRing)
{
    constexpr float InsideTheRing = 5.0f;
    const Box inside{RingPlace.left + InsideTheRing, RingPlace.top + InsideTheRing, RingPlace.right - InsideTheRing,
                     RingPlace.bottom - InsideTheRing};
    struct Middle
    {
        int level = 0;
        int percent = 0;
        int phase = 0;
    };
    for (const Middle& one :
         {Middle{1, 0, 0}, Middle{399, 53, 5}, Middle{400, 100, 10}, Middle{150, 100, 54301}, Middle{9999, 100, 66}})
    {
        SCOPED_TRACE(std::format("{} at {} %", one.level, one.percent));
        Hud::BarView view = m_view;
        view.experienceShown = true;
        view.level = one.level;
        view.experiencePercent = one.percent;
        view.experiencePhase = one.phase;
        Draw(view);

        const std::vector<DrawnPiece> texts = TextsIn(RingPlace);
        ASSERT_FALSE(texts.empty());
        const auto [highest, lowest] =
            std::ranges::minmax(texts, {}, [](const DrawnPiece& text) { return MiddleOf(text.box).y; });
        EXPECT_GE(MiddleOf(lowest.box).y - MiddleOf(highest.box).y, 5.0f) << "the level and its percent";
        for (const DrawnPiece& text : texts)
        {
            EXPECT_TRUE(IsInside(text.box, inside, 0.0f)) << testing::PrintToString(text.box);
            EXPECT_NEAR(MiddleOf(text.box).x, MiddleOf(RingPlace).x, 1.0f);
        }
    }
    ExpectNoProblem(m_documents->sink);
}

// Each slot's count and its key are inside its frame, at its corners, also with three digits.
TEST_F(ExampleHeroTest, ASlotsCountAndItsKeyAreInsideIt)
{
    for (const int count : {0, 3, 255})
    {
        SCOPED_TRACE(count);
        Hud::BarView view = m_view;
        view.quickSlotCounts = {count, count, count};
        Draw(view);

        for (const float left : {310.0f, 341.0f, 372.0f})
        {
            SCOPED_TRACE(left);
            const Box slot{left, 444.0f, left + 25.0f, 469.0f};
            const glm::vec2 middle = MiddleOf(slot);
            const std::vector<DrawnPiece> counts = TextsIn({left, slot.top, slot.right, middle.y});
            const std::vector<DrawnPiece> keys = TextsIn({left, middle.y, middle.x, slot.bottom});
            EXPECT_EQ(counts.empty(), count == 0);
            EXPECT_FALSE(keys.empty());
            for (const DrawnPiece& text : counts)
            {
                EXPECT_TRUE(IsInside(text.box, slot, 0.0f)) << testing::PrintToString(text.box);
                EXPECT_NEAR(text.box.right, slot.right - 1.5f, 1.0f);
            }
            for (const DrawnPiece& text : keys)
                EXPECT_TRUE(IsInside(text.box, slot, 0.0f)) << testing::PrintToString(text.box);
        }
    }
}

// The helps with a mark: the piece they are about.
struct Help
{
    std::string_view piece;
    Hud::BarHelp Hud::BarView::*help = nullptr;
    Hud::BarOrb Hud::BarView::*orb = nullptr;
};

// Each help is over the bar, whole on its canvas, and its point is on the middle of its piece, also in a language with
// longer words.
TEST_F(ExampleHeroTest, AHelpPointsAtItsPieceAndIsWhole)
{
    constexpr float PointHalf = 4.0f;
    const std::array<Help, 10> helps{{{"experience", &Hud::BarView::experienceHelp, nullptr},
                                      {"life", nullptr, &Hud::BarView::life},
                                      {"mana", nullptr, &Hud::BarView::mana},
                                      {"ag", &Hud::BarView::agHelp, nullptr},
                                      {"party", &Hud::BarView::partyHelp, nullptr},
                                      {"character", &Hud::BarView::characterHelp, nullptr},
                                      {"inventory", &Hud::BarView::inventoryHelp, nullptr},
                                      {"commands", &Hud::BarView::commandsHelp, nullptr},
                                      {"friends", &Hud::BarView::friendsHelp, nullptr},
                                      {"guild", &Hud::BarView::guildHelp, nullptr}}};
    const Box overTheBar{0.0f, 400.0f, 640.0f, BandY};
    for (const Help& help : helps)
    {
        for (const std::string_view text : {"Clan(G)", "Experiencia : 4294967295/4294967295"})
        {
            SCOPED_TRACE(std::format("{}: {}", help.piece, text));
            Hud::BarView view = m_view;
            view.skillListOpen = false;
            view.skillList.clear();
            view.ravenOrders.clear();
            Hud::BarHelp& shown = help.orb != nullptr ? (view.*help.orb).help : view.*help.help;
            shown = {.shown = true, .text = std::string(text)};
            view.experienceNow = "4,294,967,295";
            view.experienceNext = "4,294,967,295";
            Draw(view);

            const std::vector<Box> points = BoxesOf("punta.png");
            ASSERT_EQ(points.size(), 1u);
            const auto zone = std::ranges::find(m_zones, help.piece, &OriginalBarZone::name);
            ASSERT_NE(zone, m_zones.end());
            const float middle = static_cast<float>(zone->left + zone->right) / 2.0f;
            EXPECT_NEAR(MiddleOf(points.front()).x, middle, m_pixel);

            const DrawnWindow drawn = ReadTheList(*m_documents, Tests::HudOf(Xga), {}, m_art);
            const std::vector<DrawnPiece> words = GameGui::TextsIn(drawn, overTheBar);
            ASSERT_FALSE(words.empty());
            for (const DrawnPiece& word : words)
                EXPECT_TRUE(IsInside(word.box, overTheBar, 0.0f)) << testing::PrintToString(word.box);
            // The box of the words is over the point's whole width.
            EXPECT_TRUE(std::ranges::any_of(drawn.flats,
                                            [middle, &words](const DrawnPiece& flat)
                                            {
                                                return IsInside(words.front().box, flat.box, 0.0f) &&
                                                       flat.box.left <= middle - PointHalf &&
                                                       flat.box.right >= middle + PointHalf && flat.box.left >= 0.0f &&
                                                       flat.box.right <= 640.0f;
                                            }));
        }
    }
    ExpectNoProblem(m_documents->sink);
}

// A frame with the same view makes no geometry again.
TEST_F(ExampleHeroTest, AFrameWithTheSameViewRebuildsNothing)
{
    const auto meshesOf = [this]
    {
        Draw(m_view);
        std::vector<Render::GuiMeshId> meshes;
        for (const Render::GuiDrawCommand& command : m_documents->list.Commands())
            meshes.push_back(command.mesh);
        return meshes;
    };
    const std::vector<Render::GuiMeshId> first = meshesOf();
    EXPECT_FALSE(first.empty());
    EXPECT_EQ(meshesOf(), first);
}

// The six discs' icons: 12 x 12 in the middle of their discs, each a picture of its own. With its window open the
// friends' is lit by amigos-barra.rml, after what the game says of the friends.
struct MenuIcon
{
    std::string_view file;
    std::string_view lit;
    Box disc;
    bool Hud::BarView::*open = nullptr;
    Hud::BarHelp Hud::BarView::*help = nullptr;
};

constexpr std::string_view Disc = "barra-disco.png";
constexpr std::string_view OpenRing = "barra-disco-abierto.png";
// A ring is that much larger than its disc at each side, and an icon that much smaller.
constexpr float RingOver = 5.0f;
constexpr float IconUnder = 6.0f;

const std::array<MenuIcon, 6> MenuIcons{{{"menu-grupo.png",
                                          "menu-grupo-dorado.png",
                                          {424.0f, 450.0f, 448.0f, 474.0f},
                                          &Hud::BarView::partyOpen,
                                          &Hud::BarView::partyHelp},
                                         {"menu-personaje.png",
                                          "menu-personaje-dorado.png",
                                          {459.0f, 450.0f, 483.0f, 474.0f},
                                          &Hud::BarView::characterOpen,
                                          &Hud::BarView::characterHelp},
                                         {"menu-inventario.png",
                                          "menu-inventario-dorado.png",
                                          {494.0f, 450.0f, 518.0f, 474.0f},
                                          &Hud::BarView::inventoryOpen,
                                          &Hud::BarView::inventoryHelp},
                                         {"barra-comandos.png",
                                          "barra-comandos-dorado.png",
                                          {529.0f, 450.0f, 553.0f, 474.0f},
                                          &Hud::BarView::commandsOpen,
                                          &Hud::BarView::commandsHelp},
                                         {"menu-amigos.png",
                                          "menu-amigos-dorado.png",
                                          {564.0f, 450.0f, 588.0f, 474.0f},
                                          nullptr,
                                          &Hud::BarView::friendsHelp},
                                         {"menu-clan.png",
                                          "menu-clan-dorado.png",
                                          {599.0f, 450.0f, 623.0f, 474.0f},
                                          &Hud::BarView::guildOpen,
                                          &Hud::BarView::guildHelp}}};

Box Grown(const Box& box, float by)
{
    return {box.left - by, box.top - by, box.right + by, box.bottom + by};
}

class ExampleMenuTest : public ExampleHeroTest
{
protected:
    // No button open nor hovered.
    [[nodiscard]] Hud::BarView AtRest() const
    {
        Hud::BarView view = m_view;
        for (const MenuIcon& icon : MenuIcons)
        {
            if (icon.open != nullptr)
                view.*icon.open = false;
            (view.*icon.help).shown = false;
        }
        return view;
    }

    // The pictures of `file` drawn, the lowest first: all in the middle of the icon's disc.
    [[nodiscard]] std::vector<SkinPiece> Drawn(const MenuIcon& icon, std::string_view file) const
    {
        std::vector<SkinPiece> pieces = PiecesOfTheSkins(*m_documents, file);
        for (const SkinPiece& piece : pieces)
            EXPECT_TRUE(AreNear(piece.box, Grown(icon.disc, -IconUnder), m_pixel))
                << file << testing::PrintToString(piece.box);
        return pieces;
    }
};

// The PNGs carry their gold: untinted is as painted.
bool IsUntinted(const SkinPiece& piece)
{
    return piece.color.r == 1.0f && piece.color.g == 1.0f && piece.color.b == 1.0f;
}

TEST_F(ExampleMenuTest, AtRestEachIconIsDrawnOnceOnItsDiscAsPainted)
{
    Draw(AtRest());

    const std::vector<Box> discs = BoxesOf(Disc);
    ASSERT_EQ(discs.size(), MenuIcons.size());
    for (const MenuIcon& icon : MenuIcons)
    {
        SCOPED_TRACE(icon.file);
        EXPECT_TRUE(
            std::ranges::any_of(discs, [this, &icon](const Box& disc) { return AreNear(disc, icon.disc, m_pixel); }));
        const std::vector<SkinPiece> drawn = Drawn(icon, icon.file);
        ASSERT_EQ(drawn.size(), 1u);
        EXPECT_TRUE(IsUntinted(drawn.front()));
        EXPECT_TRUE(Drawn(icon, icon.lit).empty());
    }
    EXPECT_TRUE(BoxesOf(OpenRing).empty());
    ExpectNoProblem(m_documents->sink);
}

TEST_F(ExampleMenuTest, AHoveredIconIsDrawnLit)
{
    for (const MenuIcon& hovered : MenuIcons)
    {
        SCOPED_TRACE(hovered.file);
        Hud::BarView view = AtRest();
        (view.*hovered.help) = {.shown = true, .text = "Ayuda"};
        Draw(view);

        for (const MenuIcon& icon : MenuIcons)
            EXPECT_EQ(Drawn(icon, icon.lit).size(), icon.file == hovered.file ? 1u : 0u) << icon.lit;
    }
    ExpectNoProblem(m_documents->sink);
}

// The open window's ring of light lies between the two.
TEST_F(ExampleMenuTest, AnOpenWindowsIconIsLitOverItsRing)
{
    for (const MenuIcon& open : MenuIcons)
    {
        if (open.open == nullptr)
            continue;
        SCOPED_TRACE(open.file);
        Hud::BarView view = AtRest();
        view.*open.open = true;
        Draw(view);

        const std::vector<SkinPiece> resting = Drawn(open, open.file);
        const std::vector<SkinPiece> lit = Drawn(open, open.lit);
        const std::vector<SkinPiece> rings = PiecesOfTheSkins(*m_documents, OpenRing);
        ASSERT_EQ(resting.size(), 1u);
        ASSERT_EQ(lit.size(), 1u);
        ASSERT_EQ(rings.size(), 1u);
        EXPECT_TRUE(AreNear(rings.front().box, Grown(open.disc, RingOver), m_pixel));
        EXPECT_LT(resting.front().order, rings.front().order);
        EXPECT_LT(rings.front().order, lit.front().order);
    }
    ExpectNoProblem(m_documents->sink);
}

// The lit icon has the resting one's shape and is clearly lighter.
TEST(ExampleBarArtTest, TheLitIconsHaveTheSameShapeAndAreLighter)
{
    for (const MenuIcon& icon : MenuIcons)
    {
        SCOPED_TRACE(icon.lit);
        const auto resting = ExampleArtOf(ExampleRoot() / icon.file);
        const auto lit = ExampleArtOf(ExampleRoot() / icon.lit);
        ASSERT_TRUE(resting.has_value());
        ASSERT_TRUE(lit.has_value());
        ASSERT_EQ(lit->pixels.size(), resting->pixels.size());
        int gained = 0;
        int painted = 0;
        for (std::size_t at = 0; at < lit->pixels.size(); at += 4)
        {
            ASSERT_EQ(lit->pixels[at + 3], resting->pixels[at + 3]);
            if (resting->pixels[at + 3] < 128)
                continue;
            gained += (lit->pixels[at] + lit->pixels[at + 1] + lit->pixels[at + 2]) -
                      (resting->pixels[at] + resting->pixels[at + 1] + resting->pixels[at + 2]);
            ++painted;
        }
        ASSERT_GT(painted, 0);
        EXPECT_GT(gained / painted, 60);
    }
}

TEST(ExampleBarArtTest, ThePiecesHoldFourPixelsAUnitAndTheOldOnesAreGone)
{
    struct Picture
    {
        std::string_view file;
        int width = 0;
        int height = 0;
    };
    constexpr std::array<Picture, 47> Pictures{{{"panel.png", 2560, 192},
                                                {"circulo-fondo.png", 168, 168},
                                                {"circulo-oro.png", 168, 168},
                                                {"linea-canal.png", 48, 14},
                                                {"linea-vida.png", 48, 14},
                                                {"linea-veneno.png", 48, 14},
                                                {"linea-mana.png", 48, 14},
                                                {"linea-ag.png", 48, 14},
                                                {"casillero.png", 100, 100},
                                                {"barra-disco.png", 96, 96},
                                                {"barra-disco-abierto.png", 136, 136},
                                                {"aviso.png", 32, 32},
                                                {"menu-grupo.png", 48, 48},
                                                {"menu-grupo-dorado.png", 48, 48},
                                                {"menu-personaje.png", 48, 48},
                                                {"menu-personaje-dorado.png", 48, 48},
                                                {"menu-inventario.png", 48, 48},
                                                {"menu-inventario-dorado.png", 48, 48},
                                                {"barra-comandos.png", 48, 48},
                                                {"barra-comandos-dorado.png", 48, 48},
                                                {"menu-amigos.png", 48, 48},
                                                {"menu-amigos-dorado.png", 48, 48},
                                                {"menu-clan.png", 48, 48},
                                                {"menu-clan-dorado.png", 48, 48},
                                                {"circulo-tramo.png", 168, 168},
                                                {"circulo-unido.png", 168, 168},
                                                {"circulo-luz.png", 168, 168},
                                                {"circulo-aro.png", 168, 168},
                                                {"circulo-centro.png", 168, 168},
                                                {"borde-luz.png", 336, 24},
                                                {"linea-rastro-vida.png", 48, 14},
                                                {"linea-rastro-veneno.png", 48, 14},
                                                {"linea-rastro-mana.png", 48, 14},
                                                {"linea-rastro-ag.png", 48, 14},
                                                {"linea-punta-vida.png", 72, 40},
                                                {"linea-punta-veneno.png", 72, 40},
                                                {"linea-punta-mana.png", 72, 40},
                                                {"linea-punta-ag.png", 72, 40},
                                                {"linea-brillo.png", 184, 14},
                                                {"linea-reflejo.png", 152, 14},
                                                {"linea-latido.png", 48, 14},
                                                {"linea-halo.png", 96, 62},
                                                {"lista-marco.png", 160, 184},
                                                {"lista-destello.png", 192, 224},
                                                {"cinta-sombra.png", 80, 112},
                                                {"cinta-luces.png", 1088, 336},
                                                {"cinta-pulso.png", 192, 224}}};
    for (const Picture& picture : Pictures)
    {
        SCOPED_TRACE(picture.file);
        const auto png = ExampleArtOf(ExampleRoot() / picture.file);
        ASSERT_TRUE(png.has_value());
        EXPECT_EQ(png->width, picture.width);
        EXPECT_EQ(png->height, picture.height);
    }
    for (const std::string_view old :
         {"barras-canal.png", "barras-marco.png", "barras-adornos.png", "ag-canal.png", "ag-marco.png",
          "ag-adornos.png", "relleno-veneno.png", "relleno-mana.png", "relleno-ag.png", "filo.png", "hueco-xp.png",
          "marcas-xp.png", "fase.png", "plinto.png", "cuenta.png", "carta.png", "carta-nueva.png",
          "menu-comandos-dorado.png"})
        EXPECT_FALSE(std::filesystem::exists(ExampleRoot() / old)) << old;
}
} // namespace
} // namespace Client::GameGui
