#include "ChaosMix/ChaosBoxView.h"
#include "ChaosMix/ChaosBoxDrawing.h"
#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Kernel/NpcGrids.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Render/CanvasTransform.h"
#include "Session/RuntimeStates.h"
#include "Tables/GameData.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/ItemMarks.h"
#include "Ui/PanelRegistry.h"
#include "Ui/UiCanvas.h"
#include "Render/SpriteVertex.h"
#include "support/ChaosScenes.h"
#include "support/FrontEndScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ShopScenes.h"
#include "Core/Windows1252BestFit.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"

#include "CastleSiege/CastleSiegeState.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Tables/TextTable.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Kernel/ActorState.h"
#include "Kernel/CastleTaxes.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"
#include "support/RecordingTextDrawer.h"
#include "support/SceneDataFiles.h"
#include <memory>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <functional>
#include <tuple>
#include <filesystem>
#include <algorithm>

// The chaos box's view (shop Task 13), over every state of its recording.
namespace
{
using Client::ChaosMix::ChaosBoxView;
using Client::Kernel::ChaosBoxLayout;
using Client::Tests::PieceDrawing;
using Client::Tests::PieceState;
using Client::Tests::ShopScene;

constexpr Client::Core::PixelSize Screen{1920, 1080};

// Keeps the views the fill hands over, and `placed` as the boxes it gives back.
struct Port
{
    std::vector<ChaosBoxView> views;
    std::optional<ChaosBoxLayout> placed;

    void Wire(ShopScene& scene)
    {
        scene.world.States().chaosMix.ports.show = [this](const ChaosBoxView& view)
        {
            views.push_back(view);
            return placed;
        };
    }
};

// The texts of the view in the order the box draws them.
[[nodiscard]] std::vector<std::string> TextsOf(const ChaosBoxView& view)
{
    std::vector<std::string> texts{view.title,      view.tax,   view.name,  view.rate,
                                   view.potionLine, view.price, view.jewel, view.jewelSecond};
    for (const Client::ChaosMix::ChaosWarning& warning : view.warnings)
        texts.push_back(warning.text);
    if (view.mixHelp.shown)
        texts.push_back(view.mixHelp.text);
    std::erase(texts, std::string());
    return texts;
}

[[nodiscard]] std::string HexOf(const std::string& utf8)
{
    std::string hex;
    for (const char byte : Client::Core::EncodeWindows1252Xp(utf8).value_or(std::string()))
        hex += std::format("{:02x}", static_cast<unsigned char>(byte));
    return hex;
}

// The same as after.txt writes them: the game's bytes in hex, joined by "|".
[[nodiscard]] std::string HexOfTheTexts(const ChaosBoxView& view)
{
    std::string joined;
    for (const std::string& text : TextsOf(view))
    {
        if (!joined.empty())
            joined += '|';
        joined += HexOf(text);
    }
    return joined.empty() ? "-" : joined;
}

[[nodiscard]] std::filesystem::path DataOf(std::string_view name)
{
    return Client::Tests::RecordedDataDir() / "shop" / "caos" / name;
}

// What the state leaves but its texts and their styles.
[[nodiscard]] std::string WhatIsLeft(const std::string& after)
{
    return Client::Tests::WithoutTheTexts(after.substr(0, after.find(" styles=")));
}

class ChaosViewTest : public Client::Tests::GoldenDataTest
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

    [[nodiscard]] static PieceState StateNamed(std::string_view name)
    {
        for (PieceState& state : Client::Tests::ChaosBoxStates())
        {
            if (state.name == name)
                return std::move(state);
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    // The view of `state`, with `change` made to the scene after it.
    [[nodiscard]] std::optional<ChaosBoxView>
    ViewOf(std::string_view name, const std::function<void(ShopScene&)>& change = [](ShopScene&) {})
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        PieceState state = StateNamed(name);
        state.setUp = [first = state.setUp, &change](ShopScene& over)
        {
            first(over);
            change(over);
        };
        static_cast<void>(Client::Tests::DrawThePiece(scene, state));
        if (port.views.empty())
            return std::nullopt;
        return port.views.front();
    }

    // The error of the box's draw over `state` with `change`.
    [[nodiscard]] std::string ErrorOf(std::string_view name, const std::function<void(ShopScene&)>& change)
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        StateNamed(name).setUp(scene);
        change(scene);
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
        const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
        const auto drawn = Client::ChaosMix::DrawTheChaosBox(context, panels, scene.world.States().chaosMix,
                                                             scene.world.States().castleSiege.taxes);
        // A box that stops shows nothing.
        EXPECT_EQ(port.views.empty(), !drawn.HasValue());
        return drawn.HasValue() ? std::string() : drawn.Error();
    }

    Client::Tables::GameData m_data;
};

void ExpectTheCellsOfTheBox(const ShopScene& scene, const ChaosBoxView& view, const std::string& name)
{
    const auto& box = scene.world.NpcGrids().chaosBox;
    ASSERT_EQ(view.cells.size(), 32U) << name;
    Client::Ui::ItemMark inEffect{};
    for (std::size_t at = 0; at < view.cells.size(); ++at)
    {
        inEffect = Client::Ui::ItemMarkOfWarning(box.at(at).warning).value_or(inEffect);
        EXPECT_EQ(view.cells[at].filled, box.at(at).id != Client::Kernel::EmptyOwnItemId) << name << " " << at;
        EXPECT_EQ(view.cells[at].mark, inEffect) << name << " " << at;
    }
}

// The kinds against the colors the recorded draw gave the same text.
void ExpectTheKinds(const std::string& recorded, const ChaosBoxView& view, const std::string& name)
{
    const auto colorOf = [&recorded](const std::string& text)
    { return Client::Tests::RecordedColorOf(recorded, HexOf(text)); };
    const auto hexOf = [](const Client::Render::Text::TextColors& colors)
    { return std::format("{:08x}", Client::Render::BitsOf(colors.text)); };
    if (!view.name.empty())
    {
        const auto& colors = view.named ? Client::ChaosMix::ChaosMixNameColors : Client::ChaosMix::ChaosNoMixNameColors;
        EXPECT_EQ(colorOf(view.name), hexOf(colors)) << name;
    }
    if (!view.rate.empty())
    {
        const auto& colors = view.rateBonus ? Client::ChaosMix::ChaosMixNameColors : Client::ChaosMix::ChaosLineColors;
        EXPECT_EQ(colorOf(view.rate), hexOf(colors)) << name;
    }
}

// The view and what the fill left, against the recorded draw of the state at the same size.
void ExpectTheRecordedDraw(const PieceDrawing& with, const ChaosBoxView& view, const std::string& name)
{
    const std::string recorded = Client::Tests::RecordedAfterOf(DataOf("after.txt"), name, Screen);
    ASSERT_FALSE(recorded.empty()) << name;
    EXPECT_EQ(WhatIsLeft(with.after), WhatIsLeft(recorded)) << name;
    EXPECT_EQ(HexOfTheTexts(view), Client::Tests::DrawnTextsOf(recorded)) << name;
    ExpectTheKinds(recorded, view, name);
}

TEST_F(ChaosViewTest, EachStateFillsItsView)
{
    const auto handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    for (const PieceState& state : Client::Tests::ChaosBoxStates())
    {
        ShopScene filled(m_data, Screen);
        Port port;
        port.Wire(filled);
        const PieceDrawing with = Client::Tests::DrawThePiece(filled, state);
        EXPECT_TRUE(with.vertices.empty()) << state.name << ": with a port the box draws nothing";
        const auto out = std::ranges::find_if(handOffs, [&state](const Client::Tests::RecordedCase& seam)
                                              { return seam.screen == Screen && seam.name == "out " + state.name; });
        ASSERT_NE(out, handOffs.end()) << state.name;
        EXPECT_EQ(with.out, out->handOff) << state.name;
        if (state.name == "caos-cerrada")
        {
            EXPECT_TRUE(port.views.empty());
            continue;
        }
        ASSERT_EQ(port.views.size(), 1U) << state.name;
        const ChaosBoxView& view = port.views.front();
        ExpectTheRecordedDraw(with, view, state.name);
        EXPECT_EQ(view.requested, state.name == "caos-pedida") << state.name;
        EXPECT_EQ(view.tax.empty(), state.name == "caos-modo-2") << state.name;
        EXPECT_EQ(view.mixPressed, state.name == "caos-boton-apretado") << state.name;
        EXPECT_EQ(view.mixHelp.shown, state.name.starts_with("caos-boton-")) << state.name;
        EXPECT_EQ(view.rateBonus,
                  state.name == "caos-tasa-extra-devil-square" || state.name == "caos-tasa-extra-castillo-sangriento")
            << state.name;
        ExpectTheCellsOfTheBox(filled, view, state.name);
    }
}

TEST_F(ChaosViewTest, TheFillWritesThePriceTheMixButtonReads)
{
    constexpr std::array<std::pair<std::string_view, std::uint32_t>, 4> Prices{
        {{"caos-mas-10", 2'000'000}, {"caos-pedida", 0}, {"caos-par-armadura", 0}, {"caos-vacia", 0}}};
    for (const auto& [name, price] : Prices)
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        PieceState state = StateNamed(name);
        state.setUp = [first = state.setUp](ShopScene& over)
        {
            first(over);
            over.world.States().chaosMix.mixPrice = 777;
        };
        static_cast<void>(Client::Tests::DrawThePiece(scene, state));
        EXPECT_EQ(scene.world.States().chaosMix.mixPrice, price) << name;
    }
}

// A name for each text a mix's name is made of, so that no two paths can give the same.
void NameEveryMix(ShopScene& scene)
{
    scene.ownTexts = Client::Tests::TextsWith(
        scene.data, {{601, "t601"},   {602, "t602"},   {603, "t603"},   {604, "t604"},   {605, "t605"},
                     {610, "t610"},   {611, "t611"},   {612, "t612"},   {613, "t613"},   {614, "t614"},
                     {615, "t615"},   {607, "t607"},   {608, "t608"},   {609, "t609"},   {664, "t664 +%d"},
                     {1172, "capa"},  {1412, "crear"}, {1413, "t1413"}, {1414, "t1414"}, {1415, "t1415"},
                     {1921, "t1921"}, {1922, "t1922"}, {1923, "t1923"}, {1863, "armas"}, {1864, "armaduras"}});
}

TEST_F(ChaosViewTest, EachNamePathHasItsName)
{
    // The type's text is 601 + type up to 4 and 607 + type from 5; the first wings (0xb) show as the second (7).
    const std::map<std::string_view, std::string_view> names{
        {"caos-sin-mezcla", "t601"},
        {"caos-distintos", "t601"},
        {"caos-arma", "t602"},
        {"caos-devil-square", "t603"},
        {"caos-mas-10", "t604"},
        {"caos-mas-11", "t605"},
        {"caos-unirias", "t612"},
        {"caos-fruta", "t613"},
        {"caos-alas", "t614"},
        {"caos-segundas-alas", "t614"},
        {"caos-castillo-sangriento", "t615"},
        {"caos-pocion-bendicion", "t1413 crear"},
        {"caos-pocion-alma", "t1414 crear"},
        {"caos-guardian", "t1415 crear"},
        {"caos-mas-12", "t664 +12"},
        {"caos-mas-13", "t664 +13"},
        {"caos-capa", "capa"},
        {"caos-par-armadura", "t1921 crear"},
        {"caos-par-garra", "t1922 crear"},
        {"caos-par-cuerno", "t1923 crear"},
        {"caos-fenrir-de-armas", "t1923 armas crear"},
        {"caos-fenrir-de-armaduras", "t1923 armaduras crear"},
    };
    for (const auto& [state, name] : names)
    {
        const auto view = ViewOf(state, NameEveryMix);
        ASSERT_TRUE(view.has_value()) << state;
        EXPECT_EQ(view->name, name) << state;
    }
}

// Past the six rates the box does not stop: it shows the chance 0 (07 Q-C942).
TEST_F(ChaosViewTest, AnInvitationPastTheRatesShowsNoChance)
{
    const auto view = ViewOf("caos-devil-square",
                             [](ShopScene& scene)
                             {
                                 scene.world.States().chaosMix.mixLevel = 9;
                                 scene.ownTexts = Client::Tests::TextsWith(scene.data, {{584, "%s %d"}, {591, "m"}});
                             });
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->rate, "m 0");
}

TEST_F(ChaosViewTest, ALongTextStopsWithItsAddress)
{
    const auto with = [this](std::size_t index, std::size_t length)
    {
        return ErrorOf("caos-mas-10", [index, length](ShopScene& scene)
                       { scene.ownTexts = Client::Tests::TextsWith(scene.data, {{index, std::string(length, 'x')}}); });
    };
    // The name's buffer holds 0x84 bytes and the tax's 0xac.
    EXPECT_NE(with(604, 0x84).find("0x5ff2ab"), std::string::npos);
    EXPECT_EQ(with(604, 0x83), "");
    EXPECT_NE(with(1623, 0xac).find("0x5fed54"), std::string::npos);
    EXPECT_EQ(with(1623, 0xab), "");
}

TEST_F(ChaosViewTest, TheFillConvertsEveryTextToUtf8)
{
    const auto accented = [](ShopScene& scene)
    {
        scene.ownTexts = Client::Tests::TextsWith(scene.data, {{735, "t\xEDtulo"},
                                                               {1623, "tas\xE1 %d"},
                                                               {604, "n\xF3mbre"},
                                                               {584, "r\xE1te %s %d"},
                                                               {591, "m\xE9zcla"},
                                                               {1622, "z\xE9n %s %s"},
                                                               {586, "j\xF3ya %s"},
                                                               {587, "s\xE9gunda"},
                                                               {606, "a\xF1o uno"},
                                                               {607, "a\xF1o dos"},
                                                               {608, "a\xF1o tres"}});
    };
    const auto view = ViewOf("caos-boton-encima", accented);
    ASSERT_TRUE(view.has_value());
    EXPECT_EQ(view->title, "título");
    EXPECT_EQ(view->tax, "tasá 0");
    EXPECT_EQ(view->name, "nómbre");
    EXPECT_EQ(view->rate, "ráte mézcla 50");
    EXPECT_EQ(view->price, "zén 2,000,000 2,000,000");
    EXPECT_EQ(view->mixHelp.text, "mézcla");
    EXPECT_EQ(view->jewel, "jóya mézcla");
    EXPECT_EQ(view->jewelSecond, "ségunda");
    ASSERT_EQ(view->warnings.size(), 3U);
    EXPECT_EQ(view->warnings[0], (Client::ChaosMix::ChaosWarning{.row = 0, .text = "año uno"}));
    EXPECT_EQ(view->warnings[2], (Client::ChaosMix::ChaosWarning{.row = 2, .text = "año tres"}));
    const auto potion = ViewOf("caos-pocion-bendicion", [](ShopScene& scene)
                               { scene.ownTexts = Client::Tests::TextsWith(scene.data, {{590, "l\xEDnea"}}); });
    ASSERT_TRUE(potion.has_value());
    EXPECT_EQ(potion->potionLine, "línea");
}

TEST_F(ChaosViewTest, TheFillLeavesTheFontAndColorsOfTheBoxOrOfTheHelp)
{
    for (const auto& [name, font, colors] :
         {std::tuple{"caos-mas-10", Client::ChaosMix::ChaosBoxFont, Client::ChaosMix::ChaosJewelColors},
          std::tuple{"caos-pedida", Client::ChaosMix::ChaosBoxFont, Client::ChaosMix::ChaosTitleColors},
          std::tuple{"caos-boton-encima", Client::ChaosMix::ChaosHelpFont, Client::ChaosMix::AfterTheChaosHelpColors}})
    {
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        static_cast<void>(Client::Tests::DrawThePiece(scene, StateNamed(name)));
        EXPECT_EQ(scene.world.Hud().dcFont, font) << name;
        EXPECT_EQ(scene.world.Hud().textColors.text, colors.text) << name;
        EXPECT_EQ(scene.world.Hud().textColors.background, colors.background) << name;
    }
}

// With a port the box draws nothing, so only its last lines set the batch the next piece gets: white and, after the
// help's box, the blend it found set again.
TEST_F(ChaosViewTest, TheBoxLeavesWhiteAndItsBlendWithAPort)
{
    using Client::Render::BlendMode;
    using Client::Tests::BatchHandOff;
    constexpr Client::Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};
    const BatchHandOff box{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = false};
    const BatchHandOff helped{.color = White, .blend = BlendMode::Opaque, .alphaTest = false, .texture = true};
    for (const auto& [name, left] :
         {std::pair{std::string_view("caos-vacia"), box}, std::pair{std::string_view("caos-boton-encima"), helped}})
    {
        SCOPED_TRACE(name);
        ShopScene scene(m_data, Screen);
        Port port;
        port.Wire(scene);
        StateNamed(name).setUp(scene);
        scene.sprites.SetColor({0.5f, 0.25f, 0.125f, 1.0f});
        scene.sprites.SetBlend(BlendMode::Opaque);
        scene.sprites.ColorQuad(0.0f, 0.0f, 1.0f, 1.0f);
        scene.sprites.Restart();
        Client::Ui::PanelRegistry panels(scene.world, scene.random);
        Client::Ui::GameHudContext context = Client::Tests::ShopContextOf(scene);
        const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);

        ASSERT_TRUE(Client::ChaosMix::DrawTheChaosBox(context, panels, scene.world.States().chaosMix,
                                                      scene.world.States().castleSiege.taxes)
                        .HasValue());

        EXPECT_EQ(Client::Tests::HandOffOf(scene.sprites), left);
    }
}

TEST_F(ChaosViewTest, ThePortsLayoutIsKept)
{
    ShopScene scene(m_data, Screen);
    Port port;
    ChaosBoxLayout moved;
    moved.window = {100, 5, 190, 433};
    port.placed = moved;
    port.Wire(scene);
    static_cast<void>(Client::Tests::DrawThePiece(scene, StateNamed("caos-mas-10")));
    EXPECT_EQ(scene.world.GameUi().npcLayouts.chaosBox, moved);
    EXPECT_EQ(scene.world.GameUi().npcWindowX, 100);
    EXPECT_EQ(scene.world.GameUi().npcWindowY, 5);
}
} // namespace

// 0x5febf0's view (06 § La caja del caos) in 640 × 480 with made-up texts, of 6 columns per letter: the window's
// corner, the mode's title with the tax, the mix's name, rate and price, the warnings and the mix button. It takes no
// rand().
namespace
{
using Client::ChaosMix::ChaosBoxView;
using Client::ChaosMix::ChaosWarning;
using Client::Crt::CrtRandom;
using Client::Kernel::ItemState;
using Client::Kernel::WorldState;
using Client::Render::PackedColor;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x0c4a05u;
constexpr std::int32_t Left = 0x104;
// 0x5ff6f0: the mix button, 44 × 32 at (Left + 75, 300).
constexpr std::int32_t ButtonX = Left + 75;
constexpr std::int32_t ButtonY = 300;

std::map<std::size_t, std::string> ChaosTexts()
{
    return {{583, "Caos"},       {584, "%s: %d%%"},     {586, "joya para %s"}, {587, "y nada mas"},
            {588, "ojo con %s"}, {589, "puede fallar"}, {590, "o romperse"},   {591, "mezcla"},
            {601, "nada"},       {602, "arma"},         {603, "boleto"},       {604, "mas diez"},
            {606, "aviso uno"},  {607, "aviso dos"},    {608, "aviso tres"},   {610, "falla uno"},
            {611, "falla dos"},  {612, "unicornio"},    {614, "alas"},         {664, "+% d creativo"},
            {735, "Normal"},     {736, "Arma"},         {1172, "capa"},        {1412, "crear"},
            {1413, "bendicion"}, {1622, "zen %s (%s)"}, {1623, "tasa %d%%"},   {1636, "pocion %s (%s)"},
            {1863, "lobo"},      {1921, "cuerno"},      {1923, "fenrir"}};
}

class ChaosBoxFillTest : public ::testing::Test
{
protected:
    ChaosBoxFillTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->Panels().chaosBox = 1;
        for (ItemState& cell : Grids().chaosBox)
            cell = ItemState{.id = 0xffff};
        Mix().ports.show = [this](const ChaosBoxView& view)
        {
            m_view = view;
            return std::optional<Client::Kernel::ChaosBoxLayout>{};
        };
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Kernel::NpcGrids& Grids()
    {
        return m_world->NpcGrids();
    }

    Client::ChaosMix::ChaosMixState& Mix()
    {
        return States().chaosMix;
    }

    Client::Core::Expected<void, std::string> Draw(std::int32_t x = 0, std::int32_t y = 0, bool leftDown = false)
    {
        m_view.reset();
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = m_world->Hero();
        GameHudContext context{.world = *m_world,
                               .random = m_random,
                               .ownRecordDepth = m_world->OwnRecordDepth(),
                               .cellXDepth = hero.cellXAccesses,
                               .cellYDepth = hero.cellYAccesses,
                               .hud = runtime.hud,
                               .crywolfSandOverlay = runtime.crywolf.sandOverlay,
                               .sound = m_sound,
                               .sprites = m_sprites,
                               .measure = m_text,
                               .texts = m_drawnTexts,
                               .mouse = {.x = x, .y = y},
                               .leftDown = leftDown};
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::ChaosMix::DrawTheChaosBox(context, panels, States().chaosMix, States().castleSiege.taxes);
    }

    // The view of the last draw.
    [[nodiscard]] const ChaosBoxView& View() const
    {
        EXPECT_TRUE(m_view.has_value());
        static const ChaosBoxView None{};
        return m_view ? *m_view : None;
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    std::optional<Client::Audio::SoundId> m_sound{};
    Client::Render::SpriteBatch m_sprites;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(ChaosTexts());
    const Client::Tables::TextTable* m_drawnTexts = &m_texts;
    std::optional<ChaosBoxView> m_view{};
};

// 0x5febf0 with the 3 and luck, mode 0 and tax at 3, in Lorencia, Devias and Noria (the chaos goblin's): the 32 cells,
// title 735 and the tax, name 604, rate 50 + 25, price 2000000 with the tax (2060000), the chaos jewel and the 3's
// three warnings. Leaves the price in 0x7d2dca0 and the corner at (0x104, 0).
TEST_F(ChaosBoxFillTest, TheUpgradeShowsItsNameRateAndTaxedPrice)
{
    for (const std::int32_t map : {0, 2, 3})
    {
        SCOPED_TRACE(map);
        m_world->CurrentMap() = Client::Maps::MapId{map};
        m_world->GameUi().npcWindowX = 0;
        Grids().chaosBox[0] = ItemState{.id = 0x0001, .occupied = 1};
        Grids().chaosBox[8] = ItemState{.id = 0x0001};
        Mix().mixKind = 3;
        Mix().mixLuck = 1;
        Mix().chaosMixMode = 0;
        States().castleSiege.taxes.chaosBox = 3;

        const auto drawn = Draw();
        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();

        EXPECT_EQ(m_random.State(), Seed);
        EXPECT_EQ(m_world->GameUi().npcWindowX, Left);
        EXPECT_EQ(m_world->GameUi().npcWindowY, 0);
        EXPECT_EQ(Mix().mixPrice, 2'000'000u);
        const ChaosBoxView& view = View();
        ASSERT_EQ(view.cells.size(), 32u);
        for (std::size_t cell = 0; cell < view.cells.size(); ++cell)
            EXPECT_EQ(view.cells[cell].filled, cell == 0 || cell == 8) << cell;
        EXPECT_EQ(view.title, "Normal");
        EXPECT_TRUE(view.taxed);
        EXPECT_EQ(view.tax, "tasa 3%");
        EXPECT_EQ(view.name, "mas diez");
        EXPECT_TRUE(view.named);
        EXPECT_EQ(view.rate, "mezcla: 75%");
        EXPECT_FALSE(view.rateBonus);
        EXPECT_EQ(view.potionLine, "");
        EXPECT_EQ(view.price, "zen 2,060,000 (2,000,000)");
        EXPECT_EQ(view.jewel, "joya para mezcla");
        EXPECT_EQ(view.jewelSecond, "y nada mas");
        EXPECT_EQ(view.warnings, (std::vector<ChaosWarning>{{0, "aviso uno"}, {1, "aviso dos"}, {2, "aviso tres"}}));
        EXPECT_FALSE(view.mixPressed);
        EXPECT_FALSE(view.mixHelp.shown);
    }
}

// 0x5ff6f0..0x5ff816: with the mouse over the button (x87: [x, x + 44) × [y, y + 32)), pressed if the left is down,
// and help 591, which leaves the normal font and white on transparent in the DC. Outside, nothing more.
TEST_F(ChaosBoxFillTest, TheMixButtonPressesAndShowsItsHelp)
{
    Mix().mixKind = 0;
    ASSERT_TRUE(Draw(ButtonX + 43, ButtonY + 31, true).HasValue());
    EXPECT_TRUE(View().mixPressed);
    EXPECT_TRUE(View().mixHelp.shown);
    EXPECT_EQ(View().mixHelp.text, "mezcla");
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});

    ASSERT_TRUE(Draw(ButtonX + 10, ButtonY + 10, false).HasValue());
    EXPECT_FALSE(View().mixPressed);
    EXPECT_TRUE(View().mixHelp.shown);

    for (const auto& [x, y] : {std::pair{ButtonX - 1, ButtonY}, std::pair{ButtonX + 44, ButtonY},
                               std::pair{ButtonX, ButtonY - 1}, std::pair{ButtonX, ButtonY + 32}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Draw(x, y, true).HasValue());
        EXPECT_FALSE(View().mixPressed);
        EXPECT_FALSE(View().mixHelp.shown);
        EXPECT_EQ(m_world->Hud().dcFont, FontKind::Bold);
    }
}

// 0x5ff0c5..0x5ff2cd and 0x5ff2f2..0x5ff3e4: without a mix (EDI 0) name 601, rate 0 and price "0"; in mode 1, warnings
// 588 (with 591), 589 and 590 and title 736. The 0xb shows as the wings (614). The 2 with 0x7d2dc9d appends "+ n%" to
// the same buffer, in the name's color.
TEST_F(ChaosBoxFillTest, TheNameAndRateFollowTheKind)
{
    Mix().mixKind = 0;
    Mix().chaosMixMode = 1;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().title, "Arma");
    EXPECT_EQ(View().name, "nada");
    EXPECT_FALSE(View().named);
    EXPECT_EQ(View().rate, "mezcla: 0%");
    EXPECT_EQ(View().price, "zen 0 (0)");
    EXPECT_EQ(View().warnings,
              (std::vector<ChaosWarning>{{0, "ojo con mezcla"}, {1, "puede fallar"}, {2, "o romperse"}}));
    EXPECT_EQ(Mix().mixPrice, 0u);

    Mix().mixKind = 0xb;
    Mix().chaosMixMode = 0;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "alas");
    EXPECT_TRUE(View().named);
    EXPECT_TRUE(View().warnings.empty());

    Mix().mixKind = 2;
    Mix().mixLevel = 2;
    Mix().field7d2dc9d = 5;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "boleto");
    EXPECT_EQ(View().rate, "mezcla: 75% + 5%");
    EXPECT_TRUE(View().rateBonus);
    EXPECT_EQ(View().price, "zen 100,000 (100,000)");
}

// 0x5ff109..0x5ff280: the built names (0x18 with 1172, 0x16 with 664 and the type − 10, 0xf with "%s %s" and 1412,
// 0x1c with "%s %s %s" and the cape) and the potions' price (1636, with 590 below); the 5 with warnings 610 and 611.
TEST_F(ChaosBoxFillTest, TheBuiltNamesAndThePotionPrice)
{
    Mix().mixKind = 0x18;
    Mix().mixWingRate = 40;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "capa");
    EXPECT_EQ(View().rate, "mezcla: 40%");

    Mix().mixKind = 0x16;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "+ 12 creativo");

    Mix().mixKind = 0xf;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "bendicion crear");
    EXPECT_EQ(View().potionLine, "o romperse");
    EXPECT_EQ(View().price, "pocion 100,000 (100,000)");

    Mix().mixKind = 0x1c;
    Mix().mixCapeKind = 3;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "fenrir lobo crear");

    Mix().mixKind = 0x19;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().name, "cuerno crear");

    Mix().mixKind = 5;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().warnings, (std::vector<ChaosWarning>{{0, "falla uno"}, {1, "falla dos"}}));
}

// 0x5fecaa..0x5fece7 and 0x5feda3: mode 2 onward sets title 583 without the rate; with the mix requested (0x7d2dc80 at
// 2), the price at 0 and nothing but the grid and the title. Closed, nothing.
TEST_F(ChaosBoxFillTest, TheOtherModesAndTheRequestedMix)
{
    Mix().chaosMixMode = 2;
    Grids().chaosMixState = 2;
    Mix().mixPrice = 77;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(View().title, "Caos");
    EXPECT_FALSE(View().taxed);
    EXPECT_EQ(View().tax, "");
    EXPECT_TRUE(View().requested);
    EXPECT_EQ(View().name, "");
    EXPECT_TRUE(View().warnings.empty());
    EXPECT_EQ(Mix().mixPrice, 0u);

    m_world->Panels().chaosBox = 0;
    m_world->GameUi().npcWindowX = 7;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_FALSE(m_view.has_value());
    EXPECT_EQ(m_world->GameUi().npcWindowX, 7);
}

// Text 1623 empty in mode 0: the tax is still there, with nothing to say.
TEST_F(ChaosBoxFillTest, AnEmptyTaxTextStillTaxes)
{
    std::map<std::size_t, std::string> texts = ChaosTexts();
    texts[1623] = "";
    m_texts = Client::Tests::MakeTextTable(texts);

    ASSERT_TRUE(Draw().HasValue());

    EXPECT_TRUE(View().taxed);
    EXPECT_EQ(View().tax, "");
}

// 0x5fee3a: past the six rates the level-8 2 shows the chance 0 (07 Q-C942) and keeps filling; without Text.bmd, the
// error keeps the title's address.
TEST_F(ChaosBoxFillTest, AnInvitationPastTheRatesDrawsNoChance)
{
    Mix().mixKind = 2;
    Mix().mixLevel = 8;
    const auto past = Draw();
    ASSERT_TRUE(past.HasValue()) << past.Error();
    EXPECT_EQ(Mix().mixPrice, 1'600'000u);
    EXPECT_EQ(View().rate, "mezcla: 0%");

    m_drawnTexts = nullptr;
    const auto missing = Draw();
    ASSERT_FALSE(missing.HasValue());
    EXPECT_NE(missing.Error().find("0x5fed39"), std::string::npos) << missing.Error();
}
} // namespace
