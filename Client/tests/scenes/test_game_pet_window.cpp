#include "Pets/GamePetWindow.h"
#include "Kernel/WindowLayouts.h"
#include "Pets/PetView.h"
#include "Pets/PetWindowState.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Kernel/PetStats.h"
#include "Maps/MapId.h"
#include "Tables/SkillTable.h"
#include "Tables/TextTable.h"
#include "Models/LogicalAccess.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Pets/DarkSpirit.h"
#include "Ui/GameHudContext.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Audio/SoundId.h"
#include "support/RecordingTextDrawer.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The pet window's and the raven label's turn (CL9 milestone 4; 06 § El A9 de las mascotas, "La ventana de la
// mascota"): 0x424160 with 0x4249a0, 0x424e40, 0x416670, 0x4149b0 and the raven's vtable + 0xc (0x418460), at 640 ×
// 480: the view its documents get, with its rand() and its writes of the DC. The drawing is checked against the
// recorded quads by test_season1_pet. The texts are invented and are 6 columns per letter.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Pets::PetContent;
using Client::Pets::PetLayer;
using Client::Pets::PetView;
using Client::Render::SpriteBatch;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x5eed4243u;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
// 0x414fd4: the horse damage skill, with 20 damage (+0x21): 20 and 30 more.
constexpr std::uint8_t HorseSkill = 0x3e;
constexpr std::uint8_t HorseSkillDamage = 20;
constexpr auto SkillCloseRandoms = static_cast<std::uint32_t>(Client::Tables::SkillRecordSize);

std::map<std::size_t, std::string> PetTexts()
{
    return {{64, "Velocidad %d"},  {200, "Nivel %d"},     {201, "Exp %u/%u"},    {203, "Golpe %d~%d (%d)"},
            {358, "Vida %d/%d"},   {698, "Mando %d"},     {1002, "Cerrar"},      {1169, "Sin cuervo"},
            {1187, "Corcel"},      {1214, "Ave"},         {1217, "Bicho"},       {1218, "Ordenes"},
            {1219, "Libre"},       {1220, "Junto"},       {1221, "Ataca"},       {1222, "Ayuda"},
            {1223, "ayuda libre"}, {1224, "ayuda junto"}, {1225, "ayuda ataca"}, {1226, "ayuda ayuda"},
            {1233, "Sin %s"},      {1234, "Cetro +%d%%"}};
}

Client::Tables::SkillTable HorseSkills()
{
    std::vector<std::byte> plain(Client::Tables::SkillTableSize);
    plain[std::size_t{HorseSkill} * Client::Tables::SkillRecordSize + 0x21] = std::byte{HorseSkillDamage};
    const std::vector<std::byte> encrypted =
        Client::Tests::EncryptRecords(std::move(plain), Client::Tables::SkillRecordSize);
    return Client::Tables::SkillTable(std::span<const std::byte>(encrypted));
}

class GamePetWindowTest : public ::testing::TestWithParam<std::int32_t>
{
protected:
    GamePetWindowTest() : m_world(std::make_unique<WorldState>()), m_text(m_sprites)
    {
        m_sprites.Begin(Screen640);
        m_world->CurrentMap() = Client::Maps::MapId{GetParam()};
        Own().equipment[0].id = Client::Kernel::EmptyOwnItemId;
    }

    Client::Session::RuntimeStates& States()
    {
        return m_world->States();
    }

    Client::Kernel::ActorState& Hero()
    {
        return m_world->Hero();
    }

    Client::Kernel::OwnCharacterRecord& Own()
    {
        return m_world->OwnCharacter();
    }

    // The turn with the mouse at (x, y): the view the documents get in m_view, and the layers shown in m_shown.
    Client::Core::Expected<void, std::string> Draw(std::int32_t x = 0, std::int32_t y = 0)
    {
        m_shown.clear();
        m_view = {};
        States().petWindow.ports = Client::Pets::PetPorts{
            .show = [this](PetLayer layer, const PetView& view) -> std::optional<Client::Kernel::PetLayout>
            {
                if (layer == PetLayer::Window ? view.characterOpen : view.ravenShown)
                    m_shown.push_back(layer);
                m_view = view;
                return std::nullopt;
            }};
        return Turn(x, y);
    }

    // The turn with the ports the window has.
    Client::Core::Expected<void, std::string> Turn(std::int32_t x = 0, std::int32_t y = 0)
    {
        Client::Session::RuntimeStates& runtime = States();
        Client::Kernel::ActorState& hero = Hero();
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
                               .texts = &m_texts,
                               .skills = &m_skills,
                               .mouse = {.x = x, .y = y}};
        Client::Ui::PanelRegistry panels(*m_world, m_random);
        return Client::Pets::DrawThePetWindow(context, panels, States().petWindow);
    }

    // The character window and the pet window open (0x723911 at 2), on tab `tab`.
    void OpenTheWindow(std::uint8_t tab)
    {
        m_world->Panels().character = 1;
        m_world->Panels().delegated.pet = 2;
        States().petWindow.tab = tab;
    }

    void GiveTheHorse()
    {
        Hero().pet.model = 0x1c16;
        Client::Kernel::PetStats& horse = m_world->PetStats()[Client::Kernel::DarkHorsePetStats];
        horse.level = 3;
        horse.durability = 37;
        horse.experience = 1234;
        horse.nextExperience = 5678;
        horse.word0c = 100;
        horse.word0e = 150;
        horse.word10 = 7;
        horse.word12 = 9;
    }

    Client::Pets::DarkSpirit& GiveTheRaven()
    {
        Client::Pets::DarkSpirit& raven = Hero().darkSpirit.emplace();
        raven.level = 2;
        raven.durability = 300;
        raven.experience = 11;
        raven.nextExperience = 22;
        raven.word454 = 40;
        raven.word456 = 60;
        raven.word458 = 5;
        raven.word45a = 8;
        raven.order = 2;
        return raven;
    }

    // The column as the view holds it: each line's text and top.
    [[nodiscard]] std::vector<std::pair<std::string, int>> Lines() const
    {
        std::vector<std::pair<std::string, int>> lines;
        for (const Client::Pets::PetLine& line : m_view.lines)
            lines.emplace_back(line.text, line.top);
        return lines;
    }

    void ExpectRandoms(std::uint32_t count)
    {
        CrtRandom expected(Seed);
        expected.Discard(count);
        EXPECT_EQ(m_random.State(), expected.State());
    }

    std::unique_ptr<WorldState> m_world;
    CrtRandom m_random{Seed};
    std::optional<Client::Audio::SoundId> m_sound{};
    SpriteBatch m_sprites;
    PetView m_view;
    std::vector<PetLayer> m_shown;
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(PetTexts());
    Client::Tables::SkillTable m_skills = HorseSkills();
};

// 0x4249a6..0x424d9f: with the character window closed, 0x723911 at 0 and nothing else; no layer is drawn, no raven,
// no rand().
TEST_P(GamePetWindowTest, WithTheCharacterClosedItOnlyClearsTheWindow)
{
    m_world->Panels().delegated.pet = 2;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_world->Panels().delegated.pet, 0);
    EXPECT_FALSE(m_view.characterOpen);
    EXPECT_TRUE(m_shown.empty());
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x4249bf..0x424a82: with the character window open and the pet window closed, the button and, with the mouse in
// [0x217, 0x22f) × [0x18b, 0x1a3), its help (1217).
TEST_P(GamePetWindowTest, TheButtonAndItsHelp)
{
    m_world->Panels().character = 1;
    m_world->Panels().delegated.pet = 1;
    for (const auto& [x, y] :
         {std::pair{0x216, 0x18b}, std::pair{0x22f, 0x18b}, std::pair{0x217, 0x18a}, std::pair{0x217, 0x1a3}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_EQ(m_shown, std::vector<PetLayer>{PetLayer::Window});
        EXPECT_TRUE(m_view.characterOpen);
        EXPECT_FALSE(m_view.windowOpen);
        EXPECT_FALSE(m_view.buttonHelp.shown);
    }
    ASSERT_TRUE(Draw(0x22e, 0x1a2).HasValue());
    EXPECT_TRUE(m_view.buttonHelp.shown);
    EXPECT_EQ(m_view.buttonHelp.text, "Bicho");
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});
    EXPECT_EQ(m_world->Panels().delegated.pet, 1);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x424a88..0x424e2b and 0x424e40: the horse tab with the horse: the title and the names, the name and 0x4149b0's lines
// with skill 0x3e's damage. Three own record accesses (the scepter, the damage and the leadership) and the skill entry.
TEST_P(GamePetWindowTest, TheHorseTabWithTheHorse)
{
    OpenTheWindow(0);
    GiveTheHorse();
    ASSERT_TRUE(Draw().HasValue());

    EXPECT_TRUE(m_view.windowOpen);
    EXPECT_EQ(m_view.tab, 0);
    EXPECT_EQ(m_view.title, "Bicho");
    EXPECT_EQ(m_view.horseName, "Corcel");
    EXPECT_EQ(m_view.content, PetContent::Horse);
    EXPECT_EQ(m_view.name, "Corcel");
    EXPECT_EQ(m_view.level, "Nivel 3");
    EXPECT_EQ(Lines(), (std::vector<std::pair<std::string, int>>{{"Vida 37/255", 120},
                                                                 {"Exp 1234/5678", 150},
                                                                 {"Golpe 120~180 (9)", 165},
                                                                 {"Velocidad 7", 180},
                                                                 {"Mando 230", 195}}));
    // Without the leadership it asks for (3 · 15 + 185), in red.
    ASSERT_EQ(m_view.lines.size(), 5U);
    EXPECT_TRUE(m_view.lines[4].lacking);
    EXPECT_FALSE(m_view.lines[3].lacking);
    // The durability bar: 37 · 1/255 · 143 of its 145 × 8 background, from the life's line.
    EXPECT_EQ(m_view.durabilityTop, 135.0f);
    EXPECT_EQ(m_view.durabilityWidth, static_cast<float>(37.0 * static_cast<double>(1.0f / 255.0f) * 143.0));
    EXPECT_FALSE(m_view.commandsShown);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffe6e6e6u});
    ExpectRandoms(3 * OwnRecordCloseRandoms + SkillCloseRandoms);
}

// 0x414bdd..0x414d21 and 0x415321..0x415336: with a scepter (something in slot 0), its % in one more line, which type 1
// does not add to the damage (Q-C1040); with enough leadership (+0x36 + +0x20), the line is not lacking.
TEST_P(GamePetWindowTest, TheScepterLineAndEnoughLeadership)
{
    OpenTheWindow(0);
    GiveTheHorse();
    Own().equipment[0].id = 0x2a3;
    Own().equipment[0].magicPower = 25;
    Own().leadership = 200;
    Own().word36 = 30;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(Lines(), (std::vector<std::pair<std::string, int>>{{"Vida 37/255", 120},
                                                                 {"Exp 1234/5678", 150},
                                                                 {"Cetro +25%", 165},
                                                                 {"Golpe 120~180 (9)", 180},
                                                                 {"Velocidad 7", 195},
                                                                 {"Mando 230", 210}}));
    ASSERT_EQ(m_view.lines.size(), 6U);
    EXPECT_FALSE(m_view.lines[5].lacking);
    ExpectRandoms(3 * OwnRecordCloseRandoms + SkillCloseRandoms);
}

// 0x424f4d..0x424fb7: without the horse (another pet or none), "Sin Corcel". No accesses.
TEST_P(GamePetWindowTest, TheHorseTabWithoutTheHorse)
{
    OpenTheWindow(0);
    Hero().pet.model = 0x1c12;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_view.content, PetContent::NoHorse);
    EXPECT_EQ(m_view.missing, "Sin Corcel");
    EXPECT_TRUE(m_view.lines.empty());
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::BigBold);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xff3c3cdcu});
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x416670 and 0x4155c8..0x4157af: the raven tab with the raven: the title (1214), type 0's lines (the damage without
// the skill), the orders' title and their four texts; then the raven's label. Two accesses: the leadership and the
// label.
TEST_P(GamePetWindowTest, TheRavenTabWithTheRaven)
{
    OpenTheWindow(1);
    GiveTheRaven();
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_shown, (std::vector<PetLayer>{PetLayer::Window, PetLayer::Raven}));
    EXPECT_EQ(m_view.tab, 1);
    EXPECT_EQ(m_view.content, PetContent::Raven);
    EXPECT_EQ(m_view.name, "Ave");
    EXPECT_EQ(Lines(), (std::vector<std::pair<std::string, int>>{{"Vida 300/255", 120},
                                                                 {"Exp 11/22", 150},
                                                                 {"Golpe 40~60 (8)", 165},
                                                                 {"Velocidad 5", 180},
                                                                 {"Mando 215", 195}}));
    EXPECT_TRUE(m_view.lines.back().lacking);
    // The durability bar, clamped to 255.
    EXPECT_EQ(m_view.durabilityWidth, static_cast<float>(255.0 * static_cast<double>(1.0f / 255.0f) * 143.0));
    EXPECT_TRUE(m_view.commandsShown);
    EXPECT_EQ(m_view.commandsTitle, "Ordenes");
    EXPECT_EQ(m_view.commands, (std::array<std::string, 4>{"Libre", "Junto", "Ataca", "Ayuda"}));
    EXPECT_EQ(m_view.commandHelp, -1);
    ExpectRandoms(2 * OwnRecordCloseRandoms);
}

// 0x4157c5..0x415858: with the mouse over an icon, edges included, its help.
TEST_P(GamePetWindowTest, TheRavenCommandsShowTheirHelp)
{
    OpenTheWindow(1);
    GiveTheRaven();
    for (const auto& [x, y] : {std::pair{0x104 + 23, 316}, std::pair{0x104 + 24 + 23, 316}, std::pair{0x104 + 24, 259},
                               std::pair{0x104 + 24, 371}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_EQ(m_view.commandHelp, -1);
    }
    for (const auto& [x, y, command, help] :
         {std::tuple{0x104 + 24, 316, 2, "ayuda ataca"}, std::tuple{0x104 + 24 + 22, 316 + 26, 2, "ayuda ataca"},
          std::tuple{0x104 + 30, 260, 0, "ayuda libre"}})
    {
        SCOPED_TRACE(help);
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_EQ(m_view.commandHelp, command);
        EXPECT_EQ(m_view.commandHelpText, help);
    }
}

// 0x4241a0..0x424215: the raven tab without the raven, 1169 like the horse's "has none"; no label and no accesses.
TEST_P(GamePetWindowTest, TheRavenTabWithoutTheRaven)
{
    OpenTheWindow(1);
    GiveTheHorse();
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_view.content, PetContent::NoRaven);
    EXPECT_EQ(m_view.missing, "Sin cuervo");
    EXPECT_FALSE(m_view.ravenShown);
    EXPECT_EQ(m_shown, std::vector<PetLayer>{PetLayer::Window});
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x418460 without the window: the name ending at _ftol(640 − 50 − 15) + 50, the bar (0x5a6af0) with slot 1's
// durability times 50 / 255 and the order 2 icon ((2 · 32 + 6) / 256, 3 / 256). With pet 0x1c12 to 0x1c16 or Fenrir,
// 60 more to the left. One own record access.
TEST_P(GamePetWindowTest, TheRavenHudWithoutTheWindow)
{
    GiveTheRaven();
    Own().equipment[1].durability = 102;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_shown, std::vector<PetLayer>{PetLayer::Raven});
    EXPECT_TRUE(m_view.ravenShown);
    EXPECT_EQ(m_view.ravenName, "Ave");
    EXPECT_EQ(m_view.ravenLeft, 575.0f);
    EXPECT_EQ(m_view.ravenNameEnd, 625);
    EXPECT_EQ(m_view.orderLeft, 555.0f);
    EXPECT_EQ(m_view.orderU, 70.0f / 256.0f);
    EXPECT_EQ(m_view.orderV, 3.0f / 256.0f);
    EXPECT_EQ(m_view.gaugeFill, 20);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffdcdcdcu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{0x80000000u});
    ExpectRandoms(OwnRecordCloseRandoms);

    Hero().pet.model = 0x1c37;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_view.ravenNameEnd, 565);
    EXPECT_EQ(m_view.orderLeft, 495.0f);
}

// 0x41889a..0x418905: with the mouse over the icon (edges included, 12 × 20), the order's help (1219 + order). With the
// inventory open, each world width draws two rand().
TEST_P(GamePetWindowTest, TheRavenHudOrderHelpAndTheWorldWidth)
{
    GiveTheRaven().order = 1;
    for (const auto& [x, y] : {std::pair{554, 10}, std::pair{568, 10}, std::pair{560, 4}, std::pair{560, 26}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_FALSE(m_view.orderHelp.shown);
    }
    ASSERT_TRUE(Draw(567, 25).HasValue());
    EXPECT_TRUE(m_view.orderHelp.shown);
    EXPECT_EQ(m_view.orderHelp.text, "Junto");
    EXPECT_EQ(m_view.orderLeft, 555.0f);

    // 0x5bb8d0 with the inventory alone: the NPC shop and the trade, two rand() each.
    m_random = CrtRandom(Seed);
    m_world->Panels().inventory = 1;
    ASSERT_TRUE(Draw().HasValue());
    ExpectRandoms(OwnRecordCloseRandoms + 4);
}

TEST_P(GamePetWindowTest, TheCloseButtonShowsItsHelp)
{
    OpenTheWindow(0);
    Hero().pet.model = 0xffff;
    ASSERT_TRUE(Draw(0x104 + 25 + 23, 395).HasValue());
    EXPECT_TRUE(m_view.closeHelp.shown);
    EXPECT_EQ(m_view.closeHelp.text, "Cerrar");
    ASSERT_TRUE(Draw(0x104 + 25 + 24, 395).HasValue());
    EXPECT_FALSE(m_view.closeHelp.shown);
}

// The turn leaves the batch as the ported window did, whatever blend and color it entered with.
TEST_P(GamePetWindowTest, TheWindowLeavesTheBatchAlphaAndWhite)
{
    OpenTheWindow(0);
    GiveTheHorse();
    m_sprites.SetBlend(Client::Render::BlendMode::Opaque);
    m_sprites.SetColor(Client::Render::Color{1.0f, 0.0f, 0.0f, 0.5f});

    ASSERT_TRUE(Draw().HasValue());

    const Client::Tests::BatchHandOff left = Client::Tests::HandOffOf(m_sprites);
    EXPECT_EQ(left.blend, Client::Render::BlendMode::Alpha);
    EXPECT_EQ(left.color, (Client::Render::Color{1.0f, 1.0f, 1.0f, 1.0f}));
}

// Without Skill.bmd, the horse damage stops (0x414fd6); without a text, it stops with its address.
TEST_P(GamePetWindowTest, MissingTablesCut)
{
    OpenTheWindow(0);
    GiveTheHorse();
    m_world->Hud().partyCount = 0;
    Client::Session::RuntimeStates& runtime = States();
    Client::Kernel::ActorState& hero = Hero();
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
                           .texts = &m_texts};
    Client::Ui::PanelRegistry panels(*m_world, m_random);
    const auto drawn = Client::Pets::DrawThePetWindow(context, panels, States().petWindow);
    ASSERT_FALSE(drawn.HasValue());
    EXPECT_NE(drawn.Error().find("0x414fd6"), std::string::npos) << drawn.Error();

    context.texts = nullptr;
    context.skills = &m_skills;
    const auto noTexts = Client::Pets::DrawThePetWindow(context, panels, States().petWindow);
    ASSERT_FALSE(noTexts.HasValue());
    EXPECT_NE(noTexts.Error().find("0x424dfb"), std::string::npos) << noTexts.Error();
}

// The turn calls the label's port with the batch on RightTop, the screen's top edge (ADR 0031 decision 10). Where the
// label's document lies is the scene's choice: test_character_family_scenes holds it.
TEST_P(GamePetWindowTest, At75PercentTheLabelsPortIsCalledOnTheRightTopCanvas)
{
    const Client::Tests::ScopedInterfaceScale scale(75);
    GiveTheRaven();
    m_sprites.Begin(Client::Core::PixelSize{1920, 1080});
    std::vector<Client::Render::CanvasTransform> canvases;
    States().petWindow.ports.show = [this, &canvases](PetLayer layer,
                                                      const PetView&) -> std::optional<Client::Kernel::PetLayout>
    {
        if (layer == PetLayer::Raven)
            canvases.push_back(m_sprites.ActiveCanvas());
        return std::nullopt;
    };
    {
        const Client::Render::CanvasScope right(m_sprites, Client::Render::Canvas::Right);
        ASSERT_TRUE(Turn().HasValue());
    }
    ASSERT_EQ(canvases.size(), 1U);
    EXPECT_EQ(canvases[0].canvas, Client::Render::Canvas::RightTop);
    EXPECT_EQ(canvases[0].offsetY, 0);
}

INSTANTIATE_TEST_SUITE_P(Maps, GamePetWindowTest, ::testing::Values(Lorencia, Devias));
} // namespace
