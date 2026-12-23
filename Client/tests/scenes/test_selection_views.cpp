#include "Core/PixelSize.h"
#include "FrontEnd/CharacterBalloons.h"
#include "FrontEnd/CreateCharacterWindow.h"
#include "FrontEnd/CreatePreview.h"
#include "FrontEnd/SelectionBar.h"
#include "FrontEnd/SelectionDrawing.h"
#include "FrontEnd/SelectionViews.h"
#include "Input/InputState.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Pass3D.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextLayout.h"
#include "Tables/GameData.h"
#include "Tables/TextTable.h"
#include "Ui/Button.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include "support/UiInput.h"

#include <glm/ext/vector_int4.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The selection's windows fill views (front end Task 5): what each view holds at the point of the frame where its
// window is drawn, that the ported drawing from the views draws what the windows drew, and that a window takes its
// rectangles from the zones its document gives it.
namespace
{
using Client::Core::PixelSize;
using Client::FrontEnd::BalloonCount;
using Client::FrontEnd::BalloonHead;
using Client::FrontEnd::BalloonNameKind;
using Client::FrontEnd::BalloonRecord;
using Client::FrontEnd::CharacterBalloons;
using Client::FrontEnd::CreateCharacterWindow;
using Client::FrontEnd::SelectionBar;
using Client::Input::InputState;
using Client::Tests::ClickAt;
using Client::Tests::MakeTextTable;
using Client::Ui::ButtonState;
using Client::Ui::Rect;
using Client::Ui::WindowZones;

constexpr PixelSize Screen1024{1024, 768};
constexpr PixelSize Screen640{640, 480};

// The buffers of the selection's art: the bar's, the create window's and the balloon's.
Client::Ui::TextureSizes LabSizes()
{
    return Client::Tests::FakeTextureSizes({{0xc, {512, 64}},
                                            {0xd, {128, 128}},
                                            {0xe, {256, 128}},
                                            {0xf, {64, 128}},
                                            {0x10, {64, 128}},
                                            {0x11, {64, 128}},
                                            {0x12, {64, 128}},
                                            {0x13, {128, 64}},
                                            {0x724, {64, 128}},
                                            {0x725, {64, 128}}});
}

std::filesystem::path RecordedFile(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "front-end" / name;
}

// Task 2's rand.txt: the cloth's rand() the last frame of each layer took in its draw, by "<layer> <w>x<h>".
std::map<std::string, int> RecordedDrawRands()
{
    std::map<std::string, int> drawn;
    for (const std::string& line : Client::Tests::ReadLines(RecordedFile("rand.txt")))
    {
        const std::size_t draw = line.rfind(" draw +");
        EXPECT_NE(draw, std::string::npos) << line;
        if (draw == std::string::npos)
            continue;
        const std::size_t step = line.find(" step +");
        drawn[line.substr(0, step)] = std::stoi(line.substr(draw + 7));
    }
    return drawn;
}

Client::Tables::TextTable SelectionTexts()
{
    return MakeTextTable({{0, "Otro"},
                          {20, "Mago"},
                          {21, "Gran mago"},
                          {25, "Caballero"},
                          {436, "Cuenta bloqueada"},
                          {437, "www.sitio.com"},
                          {488, "Sin gremio"},
                          {1300, "Jefe"},
                          {1301, "Ayudante"},
                          {1302, "Batalla"},
                          {1330, "Miembro"},
                          {1241, "Primero"},
                          {1242, "Segundo"},
                          {1243, "Tercero"},
                          {1701, "Fuerza"},
                          {1702, "Agilidad"},
                          {1703, "Vitalidad"},
                          {1704, "Energia"},
                          {1705, "Una descripcion"},
                          {1706, "Un caballero"},
                          {1710, "Lista"},
                          {1738, "Mando"}});
}

BalloonRecord Alive(std::string name, std::uint8_t controlCode = 0, std::uint8_t guildStatus = 0xff)
{
    return BalloonRecord{.alive = true,
                         .characterClass = 0,
                         .level = 1,
                         .controlCode = controlCode,
                         .name = std::move(name),
                         .guildStatus = guildStatus};
}

std::array<std::optional<BalloonHead>, BalloonCount> HeadsAt(Client::Ui::Point point, std::uint8_t controlCode = 0)
{
    std::array<std::optional<BalloonHead>, BalloonCount> heads;
    heads.fill(BalloonHead{.point = point, .controlCode = controlCode});
    return heads;
}

int MiddleX(const Rect& rect)
{
    return rect.x + rect.width / 2;
}

int MiddleY(const Rect& rect)
{
    return rect.y + rect.height / 2;
}

std::optional<Client::FrontEnd::SelectionBarClick> StepOnce(SelectionBar& bar, InputState& input, PixelSize screen)
{
    auto click = bar.Step(input, screen);
    input.ConsumeEdges();
    return click;
}

std::optional<Client::FrontEnd::CreateWindowEvent> StepOnce(CreateCharacterWindow& window, InputState& input,
                                                            PixelSize screen)
{
    auto event = window.Step(input, screen);
    input.ConsumeEdges();
    return event;
}
} // namespace

TEST(SelectionViewsTest, TheBarViewHoldsItsBoxItsButtonsAndItsTexts)
{
    const auto texts = SelectionTexts();
    SelectionBar bar(LabSizes(), &texts);
    bar.Open();
    bar.Enable(true, false);
    bar.SetBlockedAccount(true);
    const Client::FrontEnd::SelectionBarView view = bar.View("Bienvenido", Screen1024);
    const Client::FrontEnd::SelectionBarLayout layout = Client::FrontEnd::LayoutSelectionBar(Screen1024);
    EXPECT_EQ(view.left, layout.bar.x);
    EXPECT_EQ(view.top, layout.bar.y);
    EXPECT_EQ(view.width, layout.bar.width);
    EXPECT_EQ(view.create.state, ButtonState::Normal);
    EXPECT_EQ(view.menu.state, ButtonState::Normal);
    EXPECT_EQ(view.connect.state, ButtonState::Disabled);
    EXPECT_EQ(view.remove.state, ButtonState::Disabled);
    EXPECT_EQ(view.connect.frame, 3);
    EXPECT_EQ(view.serverNotice, "Bienvenido");
    EXPECT_EQ(view.rightText, "Lista");
    EXPECT_TRUE(view.blocked);
    EXPECT_EQ(view.blockedLines[0], "Cuenta bloqueada");
    EXPECT_EQ(view.blockedLines[1], "www.sitio.com");

    bar.SetBlockedAccount(false);
    const Client::FrontEnd::SelectionBarView open = bar.View({}, Screen1024);
    EXPECT_FALSE(open.blocked);
    EXPECT_TRUE(open.blockedLines[0].empty());
    EXPECT_TRUE(open.serverNotice.empty());
}

TEST(SelectionViewsTest, TheBarViewFollowsTheMouse)
{
    SelectionBar bar(LabSizes(), nullptr);
    bar.Open();
    bar.Enable(true, true);
    const Rect connect = Client::FrontEnd::LayoutSelectionBar(Screen1024).connect;
    InputState input;
    Client::Tests::MoveMouse(input, MiddleX(connect), MiddleY(connect));
    StepOnce(bar, input, Screen1024);
    EXPECT_EQ(bar.View({}, Screen1024).connect.state, ButtonState::Hover);
    Client::Tests::PressLeft(input);
    bar.Step(input, Screen1024);
    EXPECT_EQ(bar.View({}, Screen1024).connect.state, ButtonState::Pressed);
}

TEST(SelectionViewsTest, TheCreateViewHoldsTheChosenClass)
{
    const auto texts = SelectionTexts();
    CreateCharacterWindow window(LabSizes(), &texts);
    window.Open();
    Client::Render::SpriteBatch batch;
    batch.Begin(Screen1024);
    Client::Tests::RecordingTextDrawer text(batch);
    const Client::FrontEnd::CreateView view = window.View(text, Screen1024);
    const Client::FrontEnd::CreateWindowLayout layout = Client::FrontEnd::LayoutCreateWindow(Screen1024, 1);
    EXPECT_EQ(view.left, layout.box.x);
    EXPECT_EQ(view.top, layout.box.y);
    EXPECT_EQ(view.attributesHeight, 80);
    // The Dark Knight (the build's class) is the checked one.
    EXPECT_EQ(view.classes[1].state, ButtonState::Checked);
    EXPECT_EQ(view.classes[0].state, ButtonState::Normal);
    ASSERT_EQ(view.attributes.size(), 4U);
    EXPECT_EQ(view.attributes[0].value, "28");
    EXPECT_EQ(view.attributes[0].label, "Fuerza");
    ASSERT_EQ(view.description.size(), 1U);
    EXPECT_EQ(view.description[0], "Un caballero");
    EXPECT_TRUE(view.name.empty());
    EXPECT_EQ(view.nameColumns, 0);
}

TEST(SelectionViewsTest, TheDarkLordsViewHasTheCommandAndTheTallerBox)
{
    const auto texts = SelectionTexts();
    CreateCharacterWindow window(LabSizes(), &texts);
    window.Open();
    window.EnableClasses(4);
    const Rect darkLord = Client::FrontEnd::LayoutCreateWindow(Screen1024, 4).classes[4];
    InputState input;
    ClickAt(input, MiddleX(darkLord), MiddleY(darkLord));
    ASSERT_FALSE(StepOnce(window, input, Screen1024).has_value());
    Client::Render::SpriteBatch batch;
    batch.Begin(Screen1024);
    Client::Tests::RecordingTextDrawer text(batch);
    const Client::FrontEnd::CreateView view = window.View(text, Screen1024);
    EXPECT_EQ(view.attributesHeight, 96);
    ASSERT_EQ(view.attributes.size(), 5U);
    EXPECT_EQ(view.attributes[4].value, "25");
    EXPECT_EQ(view.attributes[4].label, "Mando");
}

TEST(SelectionViewsTest, TheBalloonsViewHoldsTheTextsAndTheKinds)
{
    const auto texts = SelectionTexts();
    CharacterBalloons balloons(LabSizes(), &texts);
    balloons.Build();
    std::array<BalloonRecord, BalloonCount> records{};
    constexpr std::array<std::uint8_t, BalloonCount> Codes{0x01, 0x12, 0x04, 0x08, 0x00};
    for (std::size_t i = 0; i < 4; ++i)
        records[i] = Alive(std::format("pj{}", i), Codes[i]);
    ASSERT_TRUE(balloons.Update(records).HasValue());
    const auto view = balloons.View(HeadsAt({320, 240}, 0x80), Screen640);
    ASSERT_TRUE(view.HasValue());
    constexpr std::array<BalloonNameKind, 4> Kinds{BalloonNameKind::Ctl01, BalloonNameKind::Ctl12,
                                                   BalloonNameKind::Ctl04, BalloonNameKind::Ctl08Or20};
    for (std::size_t i = 0; i < 4; ++i)
    {
        EXPECT_TRUE(view.Value().balloons[i].shown) << i;
        EXPECT_EQ(view.Value().balloons[i].nameKind, Kinds[i]) << i;
        EXPECT_EQ(view.Value().balloons[i].name, std::format("pj{}", i));
        EXPECT_TRUE(view.Value().balloons[i].extraLines) << i;
        EXPECT_EQ(view.Value().balloons[i].extra[0], "Primero");
        EXPECT_EQ(view.Value().balloons[i].extra[2], "Tercero");
    }
    EXPECT_FALSE(view.Value().balloons[4].shown);
    EXPECT_EQ(view.Value().balloons[0].guild, "(Sin gremio)");
    EXPECT_EQ(view.Value().balloons[0].classAndLevel, "Mago 1");
    const auto plain = balloons.View(HeadsAt({320, 240}, 0x00), Screen640);
    ASSERT_TRUE(plain.HasValue());
    EXPECT_FALSE(plain.Value().balloons[0].extraLines);
}

// A pair of Windows-1252 letters: the views hold them as UTF-8 and the drawing gives the game's bytes back.
TEST(SelectionViewsTest, TextsComeComposedInUtf8)
{
    const auto texts = MakeTextTable({{20, "Mag\xF3"}, {1300, "Jef\xE9"}, {1705, "Una descripci\xF3n"}});
    CharacterBalloons balloons(LabSizes(), &texts);
    balloons.Build();
    std::array<BalloonRecord, BalloonCount> records{};
    records[0] = Alive("Ni\xF1o", 0, 0x80);
    ASSERT_TRUE(balloons.Update(records).HasValue());
    const auto view = balloons.View(HeadsAt({320, 240}), Screen640);
    ASSERT_TRUE(view.HasValue());
    EXPECT_EQ(view.Value().balloons[0].name, "Ni\xC3\xB1o");
    EXPECT_EQ(view.Value().balloons[0].guild, "(Jef\xC3\xA9)");
    EXPECT_EQ(view.Value().balloons[0].classAndLevel, "Mag\xC3\xB3 1");

    Client::Render::SpriteBatch batch;
    batch.Begin(Screen640);
    Client::Tests::RecordingTextDrawer text(batch);
    Client::FrontEnd::DrawBalloons(view.Value(), batch, text, LabSizes(), Screen640);
    ASSERT_GE(text.texts.size(), 3U);
    EXPECT_EQ(text.texts[0].text, "Ni\xF1o");
    EXPECT_EQ(text.texts[1].text, "(Jef\xE9)");

    CreateCharacterWindow window(LabSizes(), &texts);
    window.Open();
    InputState input;
    Client::Tests::TypeText(input, "Ni\xC3\xB1o");
    StepOnce(window, input, Screen640);
    const Client::FrontEnd::CreateView create = window.View(text, Screen640);
    EXPECT_EQ(create.name, "Ni\xC3\xB1o");
}

// Q-C1503: a guild rank that does not fit in its 16 bytes goes on into the class line.
TEST(SelectionViewsTest, AGuildRankSpillsAsToday)
{
    const auto texts = MakeTextTable({{20, "Mago"}, {1300, "Maestro del gremio mayor"}});
    CharacterBalloons balloons(LabSizes(), &texts);
    balloons.Build();
    std::array<BalloonRecord, BalloonCount> records{};
    records[0] = Alive("pj", 0, 0x80);
    ASSERT_TRUE(balloons.Update(records).HasValue());
    const auto view = balloons.View(HeadsAt({320, 240}), Screen640);
    ASSERT_TRUE(view.HasValue());
    EXPECT_EQ(view.Value().balloons[0].guild, "(Maestro del gre"
                                              "Mago 1");
    EXPECT_EQ(view.Value().balloons[0].classAndLevel, "Mago 1");
    // The view holds what the balloon holds, and the draw shows the same row.
    EXPECT_EQ(view.Value().balloons[0].guild, balloons.Balloons()[0].guild);
}

TEST(SelectionViewsTest, TheBalloonsBoxIsWhereTheLastDrawLeftIt)
{
    const auto texts = SelectionTexts();
    CharacterBalloons balloons(LabSizes(), &texts);
    balloons.Build();
    std::array<BalloonRecord, BalloonCount> records{};
    records[0] = Alive("pj");
    ASSERT_TRUE(balloons.Update(records).HasValue());
    const auto first = balloons.View(HeadsAt({320, 240}), Screen640);
    ASSERT_TRUE(first.HasValue());
    // On the first frame the box is at 0, 0 and the texts at the projected place.
    EXPECT_EQ(first.Value().balloons[0].boxLeft, 0);
    EXPECT_EQ(first.Value().balloons[0].boxTop, 0);
    EXPECT_GT(first.Value().balloons[0].left, 0);
    EXPECT_GT(first.Value().balloons[0].top, 0);
    // The image moved as the draw moves it.
    EXPECT_EQ(balloons.Balloons()[0].image.x, first.Value().balloons[0].left);
    EXPECT_EQ(balloons.Balloons()[0].image.y, first.Value().balloons[0].top);
    // On the next, the box is at the place the last left, and the texts at the new one.
    const auto second = balloons.View(HeadsAt({100, 100}), Screen640);
    ASSERT_TRUE(second.HasValue());
    EXPECT_EQ(second.Value().balloons[0].boxLeft, first.Value().balloons[0].left);
    EXPECT_EQ(second.Value().balloons[0].boxTop, first.Value().balloons[0].top);
    EXPECT_NE(second.Value().balloons[0].left, first.Value().balloons[0].left);
    // A shown balloon with no head fails as the draw does.
    std::array<std::optional<BalloonHead>, BalloonCount> none;
    const auto failed = balloons.View(none, Screen640);
    ASSERT_FALSE(failed.HasValue());
    EXPECT_NE(failed.Error().find("0x63ca76"), std::string::npos);
}

TEST(SelectionViewsTest, TheDefaultPreviewIsTheOriginals)
{
    const std::vector<std::string> recorded = Client::Tests::ReadLines(RecordedFile("preview.txt"));
    const auto texts = SelectionTexts();
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const Client::Render::CanvasTransform windows =
            Client::Render::ScreenLayout::For(screen).Grown(Client::Render::Canvas::Scene);
        Client::Render::SpriteBatch sprites;
        sprites.Begin(screen);
        const Client::Render::CanvasScope scope(sprites, windows);
        CreateCharacterWindow window(LabSizes(), &texts);
        for (std::uint8_t characterClass = 0; characterClass < Client::FrontEnd::CreatableClassCount; ++characterClass)
        {
            const Client::Render::ViewportRect view =
                Client::FrontEnd::PreviewViewportOf(window.PreviewBox(sprites.Screen()), sprites.Screen());
            const glm::ivec4 viewport = Client::Render::ScreenLayout::For(screen).PanelViewport(windows, view);
            const std::string line =
                std::format("{}x{} class {} viewport {} {} {} {}", screen.width, screen.height,
                            static_cast<int>(characterClass), viewport.x, viewport.y, viewport.z, viewport.w);
            EXPECT_NE(std::ranges::find(recorded, line), recorded.end()) << line;
        }
    }
}

// The window's own box: PreviewViewport keeps the original's size and PreviewViewportOf takes the view's.
TEST(SelectionViewsTest, ThePreviewViewportOfTakesItsOwnSize)
{
    const Rect box{.x = 93, .y = 37, .width = 454, .height = 406};
    const Client::Render::ViewportRect original = Client::FrontEnd::PreviewViewport(box, Screen640);
    const Client::Render::ViewportRect same =
        Client::FrontEnd::PreviewViewportOf(Rect{.x = 93, .y = 37, .width = 410, .height = 335}, Screen640);
    EXPECT_EQ(original.x, same.x);
    EXPECT_EQ(original.y, same.y);
    EXPECT_EQ(original.width, same.width);
    EXPECT_EQ(original.height, same.height);
    const Client::Render::ViewportRect larger = Client::FrontEnd::PreviewViewportOf(box, Screen640);
    EXPECT_EQ(larger.width, 454);
    EXPECT_EQ(larger.height, 406);
}

TEST(SelectionViewsTest, TheCaretFollowsTheName)
{
    const auto texts = SelectionTexts();
    for (const PixelSize screen : {Screen640, Screen1024})
    {
        Client::Render::SpriteBatch batch;
        batch.Begin(screen);
        Client::Tests::RecordingTextDrawer text(batch);
        CreateCharacterWindow window(LabSizes(), &texts);
        window.Open();
        EXPECT_EQ(window.View(text, screen).nameColumns, 0);
        InputState input;
        Client::Tests::TypeText(input, "a");
        StepOnce(window, input, screen);
        const int one = window.View(text, screen).nameColumns;
        EXPECT_EQ(one, Client::Render::Text::DesignX(text.Measure(Client::Render::Text::FontKind::Normal, "a").width,
                                                     screen));
        Client::Tests::TypeText(input, "bcdefghijk");
        StepOnce(window, input, screen);
        // The field takes 10 bytes: the name is 10 letters.
        EXPECT_EQ(window.Name().size(), 10U);
        const int ten = window.View(text, screen).nameColumns;
        EXPECT_GT(ten, one);
        EXPECT_EQ(ten, Client::Render::Text::DesignX(
                           text.Measure(Client::Render::Text::FontKind::Normal, "abcdefghij").width, screen));
    }
}

// The selection's states of the recording, drawn by each window's draw, which is now its fill and SelectionDrawing's
// drawing from the view: the same quads and the same batch after them, on both screens.
TEST(SelectionViewsTest, TheSplitDrawsTheSameSelection)
{
    const Client::Tables::GameData data = Client::Tables::LoadGameData(Client::Tests::RepoDataDir()).Value();
    const std::vector<Client::Tests::RecordedCase> recorded =
        Client::Tests::ReadRecordedCases(RecordedFile("quads.txt"));
    std::size_t compared = 0;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        for (const Client::Tests::FrontEndState& state : Client::Tests::FrontEndStates())
        {
            if (state.group != Client::Tests::FrontEndScreen::Selection)
                continue;
            const auto found = std::ranges::find_if(recorded, [&](const Client::Tests::RecordedCase& one)
                                                    { return one.name == state.name && one.screen == screen; });
            ASSERT_NE(found, recorded.end()) << state.name;
            SCOPED_TRACE(std::format("{} on {} x {}", state.name, screen.width, screen.height));
            const Client::Tests::RecordedCase drawn = Client::Tests::DrawnState(state, screen, data);
            Client::Tests::ExpectTheSameVertices(drawn.vertices, found->vertices);
            EXPECT_EQ(drawn.handOff, found->handOff);
            ++compared;
        }
    }
    EXPECT_GT(compared, 40U);
}

// The scenes' draw path (the bar, the balloons and the create window drawn from their views at the scene's points)
// against Task 2's recording: the selection's layers and the pieces they flush, their hand-offs and the rand() of each
// frame's draw, which the windows do not touch.
TEST(SelectionViewsTest, TheScenesDrawPathLeavesTheRecordedSelectionLayers)
{
    const std::vector<Client::Tests::RecordedCase> quads = Client::Tests::ReadRecordedCases(RecordedFile("quads.txt"));
    const std::vector<Client::Tests::RecordedCase> handOffs =
        Client::Tests::ReadRecordedCases(RecordedFile("handoff.txt"));
    const std::map<std::string, int> rands = RecordedDrawRands();
    std::size_t compared = 0;
    for (const PixelSize screen : Client::Tests::FrontEndScreens)
    {
        const Client::Tests::SceneLayers drawn = Client::Tests::DrawnSceneLayers(screen);
        for (const Client::Tests::RecordedCase& layer : drawn.cases)
        {
            if (!layer.name.starts_with("selection-"))
                continue;
            SCOPED_TRACE(std::format("{} on {} x {}", layer.name, screen.width, screen.height));
            const auto same = [&](const Client::Tests::RecordedCase& one)
            { return one.name == layer.name && one.screen == screen; };
            const auto quad = std::ranges::find_if(quads, same);
            const auto leaves = std::ranges::find_if(handOffs, same);
            ASSERT_NE(quad, quads.end());
            ASSERT_NE(leaves, handOffs.end());
            Client::Tests::ExpectTheSameVertices(layer.vertices, quad->vertices);
            EXPECT_EQ(layer.handOff, quad->handOff);
            EXPECT_EQ(layer.handOff, leaves->handOff);
            ++compared;
        }
        std::size_t counted = 0;
        for (const std::string& line : drawn.rands)
        {
            if (!line.starts_with("selection-"))
                continue;
            // "<layer> <w>x<h> step +A draw +B": the recorded draw count of the layer.
            const std::size_t draw = line.rfind(" draw +");
            ASSERT_NE(draw, std::string::npos) << line;
            const std::size_t step = line.find(" step +");
            const auto recordedRand = rands.find(line.substr(0, step));
            ASSERT_NE(recordedRand, rands.end()) << line;
            EXPECT_EQ(std::stoi(line.substr(draw + 7)), recordedRand->second) << line;
            EXPECT_EQ(recordedRand->second, 0) << line;
            ++counted;
        }
        EXPECT_EQ(counted, 8U);
    }
    EXPECT_GE(compared, 16U);
}

// A document that moves the bar's connect button: the press there connects, the one at the old place does not.
TEST(SelectionViewsTest, TheBarReadsItsZones)
{
    const Client::FrontEnd::SelectionBarLayout original = Client::FrontEnd::LayoutSelectionBar(Screen1024);
    Rect moved = original.connect;
    moved.x -= 90;
    const WindowZones zones = [moved](std::string_view zone, int /*index*/) -> std::optional<Rect>
    { return zone == "connect" ? std::optional<Rect>(moved) : std::nullopt; };
    const auto pressAt = [&](const Rect& where)
    {
        SelectionBar bar(LabSizes(), nullptr);
        bar.SetZones(zones);
        bar.Open();
        bar.Enable(true, true);
        InputState input;
        ClickAt(input, MiddleX(where), MiddleY(where));
        return StepOnce(bar, input, Screen1024);
    };
    const auto atTheNewPlace = pressAt(moved);
    ASSERT_TRUE(atTheNewPlace.has_value());
    EXPECT_EQ(*atTheNewPlace, Client::FrontEnd::SelectionBarClick::Connect);
    EXPECT_FALSE(pressAt(original.connect).has_value());

    // Bounds, which stops the pick, follows `bar`.
    Rect barZone = original.bar;
    barZone.y -= 12;
    SelectionBar bar(LabSizes(), nullptr);
    bar.SetZones([barZone](std::string_view zone, int) -> std::optional<Rect>
                 { return zone == "bar" ? std::optional<Rect>(barZone) : std::nullopt; });
    EXPECT_EQ(bar.Bounds(Screen1024), barZone);
    // A window with no zones, or a document without the zone, keeps the original's boxes.
    for (const WindowZones& without :
         {WindowZones{}, WindowZones([](std::string_view, int) -> std::optional<Rect> { return std::nullopt; })})
    {
        SelectionBar plain(LabSizes(), nullptr);
        plain.SetZones(without);
        EXPECT_EQ(plain.Bounds(Screen1024), original.bar);
    }
}

TEST(SelectionViewsTest, TheCreateWindowReadsItsZones)
{
    const Client::FrontEnd::CreateWindowLayout original = Client::FrontEnd::LayoutCreateWindow(Screen1024, 1);
    Rect movedClass = original.classes[3];
    movedClass.x -= 130;
    Rect movedOk = original.ok;
    movedOk.y -= 40;
    const Rect vista{.x = 300, .y = 200, .width = 300, .height = 250};
    const WindowZones zones = [=](std::string_view zone, int index) -> std::optional<Rect>
    {
        if (zone == "class" && index == 3)
            return movedClass;
        if (zone == "ok")
            return movedOk;
        if (zone == "vista")
            return vista;
        return std::nullopt;
    };
    CreateCharacterWindow window(LabSizes(), nullptr);
    window.SetZones(zones);
    window.Open();
    window.EnableClasses(4);
    // The class button at its new place picks class 3; the old place does not.
    InputState input;
    ClickAt(input, MiddleX(original.classes[3]), MiddleY(original.classes[3]));
    StepOnce(window, input, Screen1024);
    EXPECT_EQ(window.ChosenClass(), 1);
    ClickAt(input, MiddleX(movedClass), MiddleY(movedClass));
    StepOnce(window, input, Screen1024);
    EXPECT_EQ(window.ChosenClass(), 3);
    // OK at its new place submits.
    ClickAt(input, MiddleX(movedOk), MiddleY(movedOk));
    const auto event = StepOnce(window, input, Screen1024);
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(*event, Client::FrontEnd::CreateWindowEvent::Submitted);
    EXPECT_EQ(window.PreviewBox(Screen1024), vista);

    CreateCharacterWindow plain(LabSizes(), nullptr);
    const Rect box = original.box;
    EXPECT_EQ(plain.PreviewBox(Screen1024), (Rect{.x = box.x, .y = box.y, .width = 410, .height = 335}));
}

// The fills read and write what the draws did: the balloons' images move, and a bar or a create window that is not
// drawn is left as it is.
TEST(SelectionViewsTest, TheFillsKeepTheirWrites)
{
    const auto texts = SelectionTexts();
    CharacterBalloons balloons(LabSizes(), &texts);
    balloons.Build();
    std::array<BalloonRecord, BalloonCount> records{};
    records.fill(Alive("pj"));
    ASSERT_TRUE(balloons.Update(records).HasValue());
    for (const auto& balloon : balloons.Balloons())
    {
        EXPECT_EQ(balloon.image.x, 0);
        EXPECT_EQ(balloon.image.y, 0);
    }
    ASSERT_TRUE(balloons.View(HeadsAt({320, 240}), Screen640).HasValue());
    for (const auto& balloon : balloons.Balloons())
    {
        EXPECT_NE(balloon.image.x, 0);
        EXPECT_NE(balloon.image.y, 0);
    }
}
