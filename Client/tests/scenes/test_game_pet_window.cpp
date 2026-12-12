#include "Pets/GamePetWindow.h"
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
#include "support/ScopedInterfaceScale.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "support/SceneDataFiles.h"
#include "support/TableFiles.h"

#include <gtest/gtest.h>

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

// The pet window draw and the raven HUD (CL9 milestone 4; 06 § El A9 de las mascotas, "La ventana de la mascota"):
// 0x424160 with 0x4249a0, 0x424e40, 0x416670, 0x4149b0 and the raven's vtable + 0xc (0x418460), at 640 × 480. The
// texts are invented and are 6 columns per letter.
namespace
{
using Client::Crt::CrtRandom;
using Client::Kernel::WorldState;
using Client::Models::OwnRecordCloseRandoms;
using Client::Render::BlendMode;
using Client::Render::Color;
using Client::Render::SpriteBatch;
using Client::Render::SpriteVertex;
using Client::Render::Text::FontKind;
using Client::Ui::GameHudContext;

constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr std::uint32_t Seed = 0x5eed4243u;
constexpr std::int32_t Lorencia = 0;
constexpr std::int32_t Devias = 2;
// The window always goes beside the character window: 0x104.
constexpr float Left = 260.0f;
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
constexpr int NoTexture = -1;
constexpr int Marker = -2;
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

struct DrawnQuad
{
    int slot = NoTexture;
    BlendMode blend = BlendMode::Alpha;
    Color color{};
    SpriteVertex first{};
    SpriteVertex third{};
};

std::vector<DrawnQuad> QuadsOf(const SpriteBatch& sprites)
{
    std::vector<DrawnQuad> quads;
    const auto vertices = sprites.Vertices();
    for (const Client::Render::DrawCommand& command : sprites.Commands())
    {
        int slot = NoTexture;
        if (command.texture == Client::Tests::TextMarkerSlot)
            slot = Marker;
        else if (command.texture)
            slot = command.texture->value;
        for (std::size_t quad = 0; quad < command.vertexCount / 6; ++quad)
        {
            const std::size_t first = command.firstVertex + quad * 6;
            quads.push_back(DrawnQuad{.slot = slot,
                                      .blend = command.blend,
                                      .color = vertices[first].color,
                                      .first = vertices[first],
                                      .third = vertices[first + 2]});
        }
    }
    return quads;
}

// The corners in GL pixels (H − (y + h) · ry).
void ExpectQuadAt(const DrawnQuad& quad, int slot, float x, float y, float width, float height)
{
    constexpr float Tolerance = 1e-3f;
    EXPECT_EQ(quad.slot, slot);
    EXPECT_NEAR(quad.first.x, x, Tolerance);
    EXPECT_NEAR(quad.first.y, 480.0f - y, Tolerance);
    EXPECT_NEAR(quad.third.x, x + width, Tolerance);
    EXPECT_NEAR(quad.third.y, 480.0f - y - height, Tolerance);
}

std::vector<DrawnQuad> QuadsWith(const std::vector<DrawnQuad>& quads, int slot)
{
    std::vector<DrawnQuad> found;
    for (const DrawnQuad& quad : quads)
    {
        if (quad.slot == slot)
            found.push_back(quad);
    }
    return found;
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

    Client::Core::Expected<void, std::string> Draw(std::int32_t x = 0, std::int32_t y = 0)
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
                               .text = m_text,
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

    const Client::Tests::RecordedText* TextNamed(const std::string& text) const
    {
        for (const auto& recorded : m_text.texts)
        {
            if (recorded.text == text)
                return &recorded;
        }
        return nullptr;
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
    Client::Tests::RecordingTextDrawer m_text;
    Client::Tables::TextTable m_texts = Client::Tests::MakeTextTable(PetTexts());
    Client::Tables::SkillTable m_skills = HorseSkills();
};

// 0x4249a6..0x424d9f: with the character window closed, 0x723911 at 0 and nothing else; no raven, no rand().
TEST_P(GamePetWindowTest, WithTheCharacterClosedItOnlyClearsTheWindow)
{
    m_world->Panels().delegated.pet = 2;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_world->Panels().delegated.pet, 0);
    EXPECT_TRUE(QuadsOf(m_sprites).empty());
    EXPECT_TRUE(m_text.texts.empty());
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x4249bf..0x424a82: with the character window open and the pet window closed, the button (pet1.jpg, 0x65d) at
// (535, 395) and, with the mouse in [0x217, 0x22f) × [0x18b, 0x1a3), its help (1217) at (0x217, 0x17e).
TEST_P(GamePetWindowTest, TheButtonAndItsHelp)
{
    m_world->Panels().character = 1;
    m_world->Panels().delegated.pet = 1;
    for (const auto& [x, y] :
         {std::pair{0x216, 0x18b}, std::pair{0x22f, 0x18b}, std::pair{0x217, 0x18a}, std::pair{0x217, 0x1a3}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        m_sprites.Begin(Screen640);
        m_text.texts.clear();
        ASSERT_TRUE(Draw(x, y).HasValue());
        const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
        ASSERT_EQ(quads.size(), 1U);
        ExpectQuadAt(quads[0], 0x65d, 535.0f, 395.0f, 24.0f, 24.0f);
        EXPECT_FLOAT_EQ(quads[0].third.u, 0.75f);
        EXPECT_TRUE(m_text.texts.empty());
    }
    ASSERT_TRUE(Draw(0x22e, 0x1a2).HasValue());
    ASSERT_EQ(m_text.texts.size(), 1U);
    EXPECT_EQ(m_text.texts[0].text, "Bicho");
    EXPECT_EQ(m_text.texts[0].x, 0x217);
    EXPECT_EQ(m_text.texts[0].y, 0x17e);
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::Normal);
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffffffffu});
    EXPECT_EQ(m_world->Hud().textColors.background, PackedColor{});
    EXPECT_EQ(m_world->Panels().delegated.pet, 1);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x424a88..0x424e2b and 0x424e40: the horse tab with the horse. The open button (pet2.jpg), the background, the raven
// tab in gray and the horse tab in white, the lines and the frame, the close button, the title and the names; then
// Level_box, the name and 0x4149b0's lines with skill 0x3e's damage. Three own record accesses (the scepter, the damage
// and the leadership) and the skill entry.
TEST_P(GamePetWindowTest, TheHorseTabWithTheHorse)
{
    OpenTheWindow(0);
    GiveTheHorse();
    ASSERT_TRUE(Draw().HasValue());

    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ASSERT_GE(quads.size(), 15U);
    ExpectQuadAt(quads[0], 0x65e, 535.0f, 395.0f, 24.0f, 24.0f);
    ExpectQuadAt(quads[1], 0x104, Left, 0.0f, 190.0f, 256.0f);
    ExpectQuadAt(quads[2], 0x105, Left, 256.0f, 190.0f, 177.0f);
    ExpectQuadAt(quads[3], 0x646, Left + 60.0f, 67.0f, 49.0f, 16.0f);
    EXPECT_EQ(quads[3].color, (Color{0.6f, 0.6f, 0.6f, 1.0f}));
    EXPECT_FLOAT_EQ(quads[3].third.u, 0.765625f);
    ExpectQuadAt(quads[4], 0x646, Left + 15.0f, 63.0f, 49.0f, 20.0f);
    EXPECT_EQ(quads[4].color, White);
    ExpectQuadAt(quads[5], 0x117, Left, 80.0f, 190.0f, 10.0f);
    ExpectQuadAt(quads[6], 0x117, Left, 380.0f, 190.0f, 10.0f);
    EXPECT_FLOAT_EQ(quads[6].third.v, 0.625f);
    ExpectQuadAt(quads[7], NoTexture, Left + 12.0f, 90.0f, 166.0f, 1.0f);
    EXPECT_EQ(quads[7].color, (Color{0.9f, 0.9f, 0.6f, 1.0f}));
    ExpectQuadAt(quads[8], NoTexture, Left + 12.0f, 380.0f, 166.0f, 1.0f);
    ExpectQuadAt(quads[9], NoTexture, Left + 12.0f, 90.0f, 1.0f, 290.0f);
    ExpectQuadAt(quads[10], NoTexture, Left + 178.0f, 90.0f, 1.0f, 291.0f);
    ExpectQuadAt(quads[11], 0x118, Left + 25.0f, 395.0f, 24.0f, 24.0f);
    EXPECT_EQ(quads[11].blend, BlendMode::Alpha);
    for (std::size_t marker = 12; marker < 15; ++marker)
        EXPECT_EQ(quads[marker].slot, Marker);
    ExpectQuadAt(quads[15], 0xf5, Left + 13.0f, 96.0f, 75.0f, 21.0f);
    EXPECT_FLOAT_EQ(quads[15].third.u, 0.5859375f);

    // The durability bar: the 145 × 8 background and the filled part, 37 · 1/255 · 143, 6 high.
    const std::vector<DrawnQuad> bars = QuadsWith(quads, NoTexture);
    ASSERT_EQ(bars.size(), 6U);
    ExpectQuadAt(bars[4], NoTexture, Left + 24.0f, 135.0f, 145.0f, 8.0f);
    EXPECT_EQ(bars[4].color, (Color{0.2f, 0.0f, 0.0f, 1.0f}));
    const float filled = static_cast<float>(37.0 * static_cast<double>(1.0f / 255.0f) * 143.0);
    ExpectQuadAt(bars[5], NoTexture, Left + 25.0f, 136.0f, filled, 6.0f);
    EXPECT_EQ(bars[5].color, (Color{0.88235295f, 0.05882353f, 0.0f, 1.0f}));

    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 10U);
    // The title in the 120 box and the tab names, in bold.
    EXPECT_EQ(texts[0].text, "Bicho");
    EXPECT_EQ(texts[0].x, 0x104 + 0x23);
    EXPECT_EQ(texts[0].columns, 120);
    EXPECT_EQ(texts[0].style.font, FontKind::Bold);
    EXPECT_EQ(texts[0].style.colors.text, PackedColor{0xffdcdcdcu});
    EXPECT_EQ(texts[1].text, "Corcel");
    EXPECT_EQ(texts[1].x, 0x104 + 0x28 - 18);
    EXPECT_EQ(texts[1].y, 0x46);
    EXPECT_EQ(texts[2].text, "Bicho");
    EXPECT_EQ(texts[2].x, 0x104 + 0x55 - 15);
    EXPECT_EQ(texts[3].text, "Corcel");
    EXPECT_EQ(texts[3].x, 0x104 + 0x55 - 18);
    EXPECT_EQ(texts[3].y, 0x14);
    EXPECT_EQ(texts[3].style.font, FontKind::Bold);
    // The level centered in the 70 box, and the lines every 15 in the 145 one.
    EXPECT_EQ(texts[4].text, "Nivel 3");
    EXPECT_EQ(texts[4].x, 0x104 + 0xe);
    EXPECT_EQ(texts[4].y, 100);
    EXPECT_EQ(texts[4].columns, 70);
    EXPECT_EQ(texts[4].style.colors.text, PackedColor{0xff67bfdfu});
    EXPECT_EQ(texts[4].style.colors.background, PackedColor{});
    const std::vector<std::pair<std::string, int>> lines{{"Vida 37/255", 120},
                                                         {"Exp 1234/5678", 150},
                                                         {"Golpe 120~180 (9)", 165},
                                                         {"Velocidad 7", 180},
                                                         {"Mando 230", 195}};
    for (std::size_t line = 0; line < lines.size(); ++line)
    {
        SCOPED_TRACE(lines[line].first);
        EXPECT_EQ(texts[line + 5].text, lines[line].first);
        EXPECT_EQ(texts[line + 5].x, 0x104 + 0x18);
        EXPECT_EQ(texts[line + 5].y, lines[line].second);
        EXPECT_TRUE(texts[line + 5].windowed);
        EXPECT_EQ(texts[line + 5].columns, 145);
        EXPECT_EQ(texts[line + 5].firstColumn, 0);
        EXPECT_EQ(texts[line + 5].style.colors.background, PackedColor{0x80000000u});
    }
    // Without the leadership it asks for (3 · 15 + 185), in red.
    EXPECT_EQ(texts[9].style.colors.text, PackedColor{0xff3c3cdcu});
    EXPECT_EQ(texts[8].style.colors.text, PackedColor{0xffe6e6e6u});
    EXPECT_EQ(m_world->Hud().textColors.text, PackedColor{0xffe6e6e6u});
    ExpectRandoms(3 * OwnRecordCloseRandoms + SkillCloseRandoms);
}

// 0x414bdd..0x414d21 and 0x415321..0x415336: with a scepter (something in slot 0), its % in one more line, which type 1
// does not add to the damage (Q-C1040); with enough leadership (+0x36 + +0x20), the line in the others' gray.
TEST_P(GamePetWindowTest, TheScepterLineAndEnoughLeadership)
{
    OpenTheWindow(0);
    GiveTheHorse();
    Own().equipment[0].id = 0x2a3;
    Own().equipment[0].magicPower = 25;
    Own().leadership = 200;
    Own().word36 = 30;
    ASSERT_TRUE(Draw().HasValue());
    const auto* scepter = TextNamed("Cetro +25%");
    ASSERT_NE(scepter, nullptr);
    EXPECT_EQ(scepter->y, 165);
    const auto* damage = TextNamed("Golpe 120~180 (9)");
    ASSERT_NE(damage, nullptr);
    EXPECT_EQ(damage->y, 180);
    const auto* leadership = TextNamed("Mando 230");
    ASSERT_NE(leadership, nullptr);
    EXPECT_EQ(leadership->y, 210);
    EXPECT_EQ(leadership->style.colors.text, PackedColor{0xffe6e6e6u});
    ExpectRandoms(3 * OwnRecordCloseRandoms + SkillCloseRandoms);
}

// 0x424f4d..0x424fb7: without the horse (another pet or none), "Sin Corcel" in the big bold font, in black at
// (x + 0x5f, 0xdc) and in red at (x + 0x5e, 0xdb), centered. No accesses.
TEST_P(GamePetWindowTest, TheHorseTabWithoutTheHorse)
{
    OpenTheWindow(0);
    Hero().pet.model = 0x1c12;
    ASSERT_TRUE(Draw().HasValue());
    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 5U);
    for (std::size_t text = 3; text < 5; ++text)
    {
        EXPECT_EQ(texts[text].text, "Sin Corcel");
        EXPECT_EQ(texts[text].style.font, FontKind::BigBold);
        EXPECT_EQ(texts[text].style.colors.background, PackedColor{});
    }
    EXPECT_EQ(texts[3].x, 0x104 + 0x5f - 30);
    EXPECT_EQ(texts[3].y, 0xdc);
    EXPECT_EQ(texts[3].style.colors.text, PackedColor{0xff000000u});
    EXPECT_EQ(texts[4].x, 0x104 + 0x5e - 30);
    EXPECT_EQ(texts[4].y, 0xdb);
    EXPECT_EQ(texts[4].style.colors.text, PackedColor{0xff3c3cdcu});
    EXPECT_TRUE(QuadsWith(QuadsOf(m_sprites), 0xf5).empty());
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x416670 and 0x4155c8..0x4157af: the raven tab with the raven: the two Level_box, the title (1214) in the 120 box,
// type 0's lines (the damage without the skill), the orders title and their four icons with their text; then the
// raven HUD. Two accesses: the leadership and the HUD.
TEST_P(GamePetWindowTest, TheRavenTabWithTheRaven)
{
    OpenTheWindow(1);
    GiveTheRaven();
    ASSERT_TRUE(Draw().HasValue());
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    ExpectQuadAt(quads[3], 0x646, Left + 15.0f, 67.0f, 49.0f, 16.0f);
    EXPECT_EQ(quads[3].color, (Color{0.6f, 0.6f, 0.6f, 1.0f}));
    ExpectQuadAt(quads[4], 0x646, Left + 60.0f, 63.0f, 49.0f, 20.0f);
    const std::vector<DrawnQuad> backs = QuadsWith(quads, 0xf5);
    ASSERT_EQ(backs.size(), 2U);
    ExpectQuadAt(backs[0], 0xf5, Left + 13.0f, 96.0f, 75.0f, 21.0f);
    ExpectQuadAt(backs[1], 0xf5, Left + 13.0f, 236.0f, 75.0f, 21.0f);
    // The four command.jpg icons and the HUD's order icon.
    const std::vector<DrawnQuad> icons = QuadsWith(quads, 0x12c);
    ASSERT_EQ(icons.size(), 5U);
    for (std::size_t icon = 0; icon < 4; ++icon)
    {
        SCOPED_TRACE(icon);
        ExpectQuadAt(icons[icon], 0x12c, Left + 24.0f, 260.0f + 28.0f * static_cast<float>(icon), 22.0f, 26.0f);
        EXPECT_FLOAT_EQ(icons[icon].first.u, 0.125f * static_cast<float>(icon));
        EXPECT_FLOAT_EQ(icons[icon].third.u, 0.125f * static_cast<float>(icon + 1));
        EXPECT_FLOAT_EQ(icons[icon].third.v, 0.13671875f);
    }
    // The durability bar, clamped to 255.
    const std::vector<DrawnQuad> bars = QuadsWith(quads, NoTexture);
    ASSERT_GE(bars.size(), 6U);
    ExpectQuadAt(bars[5], NoTexture, Left + 25.0f, 136.0f, 143.0f, 6.0f);

    const auto* title = TextNamed("Ave");
    ASSERT_NE(title, nullptr);
    EXPECT_EQ(title->x, 0x104 + 0x23);
    EXPECT_EQ(title->y, 0x14);
    EXPECT_EQ(title->columns, 120);
    const auto* life = TextNamed("Vida 300/255");
    ASSERT_NE(life, nullptr);
    EXPECT_EQ(life->y, 120);
    const auto* damage = TextNamed("Golpe 40~60 (8)");
    ASSERT_NE(damage, nullptr);
    EXPECT_EQ(damage->y, 165);
    const auto* leadership = TextNamed("Mando 215");
    ASSERT_NE(leadership, nullptr);
    EXPECT_EQ(leadership->y, 195);
    EXPECT_EQ(leadership->style.colors.text, PackedColor{0xff3c3cdcu});
    const auto* orders = TextNamed("Ordenes");
    ASSERT_NE(orders, nullptr);
    EXPECT_EQ(orders->x, 0x104 + 0xe);
    EXPECT_EQ(orders->y, 0xf0);
    EXPECT_EQ(orders->columns, 70);
    EXPECT_EQ(orders->style.colors.text, PackedColor{0xff67bfdfu});
    EXPECT_EQ(orders->style.colors.background, PackedColor{0x0000000fu});
    const std::vector<std::string> names{"Libre", "Junto", "Ataca", "Ayuda"};
    for (std::size_t command = 0; command < names.size(); ++command)
    {
        const auto* name = TextNamed(names[command]);
        ASSERT_NE(name, nullptr) << names[command];
        EXPECT_EQ(name->x, 0x104 + 24 + 30);
        EXPECT_EQ(name->y, 270 + 28 * static_cast<int>(command));
        EXPECT_FALSE(name->windowed);
        EXPECT_EQ(name->style.colors.text, PackedColor{0xffe6e6e6u});
    }
    EXPECT_EQ(TextNamed("Sin cuervo"), nullptr);
    ExpectRandoms(2 * OwnRecordCloseRandoms);
}

// 0x4157c5..0x415858: with the mouse over an icon, edges included, its help at the icon's corner.
TEST_P(GamePetWindowTest, TheRavenCommandsShowTheirHelp)
{
    OpenTheWindow(1);
    GiveTheRaven();
    for (const auto& [x, y] : {std::pair{0x104 + 23, 316}, std::pair{0x104 + 24 + 23, 316}, std::pair{0x104 + 24, 259},
                               std::pair{0x104 + 24, 371}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        m_text.texts.clear();
        ASSERT_TRUE(Draw(x, y).HasValue());
        for (const auto& text : m_text.texts)
            EXPECT_EQ(text.text.find("ayuda"), std::string::npos) << text.text;
    }
    for (const auto& [x, y, help] :
         {std::tuple{0x104 + 24, 316, "ayuda ataca"}, std::tuple{0x104 + 24 + 22, 316 + 26, "ayuda ataca"},
          std::tuple{0x104 + 30, 260, "ayuda libre"}})
    {
        SCOPED_TRACE(help);
        m_text.texts.clear();
        ASSERT_TRUE(Draw(x, y).HasValue());
        const auto* found = TextNamed(help);
        ASSERT_NE(found, nullptr);
        EXPECT_EQ(found->x, 0x104 + 24);
        EXPECT_EQ(found->y, help == std::string("ayuda libre") ? 260 : 316);
    }
}

// 0x4241a0..0x424215: the raven tab without the raven, 1169 like the horse's "has none"; no HUD and no accesses.
TEST_P(GamePetWindowTest, TheRavenTabWithoutTheRaven)
{
    OpenTheWindow(1);
    GiveTheHorse();
    ASSERT_TRUE(Draw().HasValue());
    const auto& texts = m_text.texts;
    ASSERT_EQ(texts.size(), 5U);
    EXPECT_EQ(texts[3].text, "Sin cuervo");
    EXPECT_EQ(texts[3].x, 0x104 + 0x5f - 30);
    EXPECT_EQ(texts[3].style.colors.text, PackedColor{0xff000000u});
    EXPECT_EQ(texts[4].text, "Sin cuervo");
    EXPECT_EQ(texts[4].y, 0xdb);
    EXPECT_EQ(texts[4].style.colors.text, PackedColor{0xff3c3cdcu});
    EXPECT_EQ(texts[4].style.font, FontKind::BigBold);
    EXPECT_EQ(m_random.State(), Seed);
}

// 0x418460 without the window: the bold name ending at _ftol(640 − 50 − 15) + 50, the bar (0x5a6af0) with slot 1's
// durability times 50 / 255 and the order 2 icon ((2 · 32 + 6) / 256, 3 / 256). With pet 0x1c12 to 0x1c16 or Fenrir,
// 60 more to the left. One own record access.
TEST_P(GamePetWindowTest, TheRavenHudWithoutTheWindow)
{
    GiveTheRaven();
    Own().equipment[1].durability = 102;
    ASSERT_TRUE(Draw().HasValue());
    ASSERT_EQ(m_text.texts.size(), 1U);
    EXPECT_EQ(m_text.texts[0].text, "Ave");
    EXPECT_EQ(m_text.texts[0].x, 575 + 50 - 18);
    EXPECT_EQ(m_text.texts[0].y, 4);
    EXPECT_EQ(m_text.texts[0].style.font, FontKind::Bold);
    EXPECT_EQ(m_text.texts[0].style.colors.text, PackedColor{0xffdcdcdcu});
    EXPECT_EQ(m_text.texts[0].style.colors.background, PackedColor{0x80000000u});
    const std::vector<DrawnQuad> quads = QuadsOf(m_sprites);
    const std::vector<DrawnQuad> icons = QuadsWith(quads, 0x12c);
    ASSERT_EQ(icons.size(), 1U);
    ExpectQuadAt(icons[0], 0x12c, 555.0f, 5.0f, 16.0f, 20.0f);
    EXPECT_FLOAT_EQ(icons[0].first.u, 70.0f / 256.0f);
    EXPECT_FLOAT_EQ(icons[0].first.v, 3.0f / 256.0f);
    EXPECT_FLOAT_EQ(icons[0].third.u, 70.0f / 256.0f + 0.078125f);
    // The bar: the filled part is 102 · 50 / 255 = 20, at (x + 2, 18).
    const std::vector<DrawnQuad> bars = QuadsWith(quads, NoTexture);
    ASSERT_FALSE(bars.empty());
    ExpectQuadAt(bars.back(), NoTexture, 577.0f, 18.0f, 20.0f, 2.0f);
    ExpectRandoms(OwnRecordCloseRandoms);

    m_sprites.Begin(Screen640);
    m_text.texts.clear();
    Hero().pet.model = 0x1c37;
    ASSERT_TRUE(Draw().HasValue());
    EXPECT_EQ(m_text.texts[0].x, 515 + 50 - 18);
    ExpectQuadAt(QuadsWith(QuadsOf(m_sprites), 0x12c)[0], 0x12c, 495.0f, 5.0f, 16.0f, 20.0f);
}

// 0x41889a..0x418905: with the mouse over the icon (edges included, 12 × 20), the order's help (1219 + order) at
// (_ftol(x), 25). With the inventory open, each world width draws two rand().
TEST_P(GamePetWindowTest, TheRavenHudOrderHelpAndTheWorldWidth)
{
    GiveTheRaven().order = 1;
    for (const auto& [x, y] : {std::pair{554, 10}, std::pair{568, 10}, std::pair{560, 4}, std::pair{560, 26}})
    {
        SCOPED_TRACE(testing::Message() << x << ", " << y);
        m_text.texts.clear();
        ASSERT_TRUE(Draw(x, y).HasValue());
        EXPECT_EQ(m_text.texts.size(), 1U);
    }
    m_text.texts.clear();
    ASSERT_TRUE(Draw(567, 25).HasValue());
    ASSERT_EQ(m_text.texts.size(), 2U);
    EXPECT_EQ(m_text.texts[1].text, "Junto");
    EXPECT_EQ(m_text.texts[1].x, 555);
    EXPECT_EQ(m_text.texts[1].y, 25);
    EXPECT_EQ(m_world->Hud().dcFont, FontKind::Normal);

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
    const auto* help = TextNamed("Cerrar");
    ASSERT_NE(help, nullptr);
    EXPECT_EQ(help->x, 0x104 + 25);
    EXPECT_EQ(help->y, 382);
    m_text.texts.clear();
    ASSERT_TRUE(Draw(0x104 + 25 + 24, 395).HasValue());
    EXPECT_EQ(TextNamed("Cerrar"), nullptr);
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
                           .text = m_text,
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

// ADR 0031 decision 10: at 75 % the right canvas lies on the bottom of a 1080p screen, but the raven's label keeps its
// rows from the screen's top (GL's y from the bottom), on the right edge.
TEST_P(GamePetWindowTest, At75PercentTheRavenHudStaysOnTheScreensTop)
{
    const Client::Tests::ScopedInterfaceScale scale(75);
    GiveTheRaven();
    m_sprites.Begin(Client::Core::PixelSize{1920, 1080});
    {
        const Client::Render::CanvasScope right(m_sprites, Client::Render::Canvas::Right);
        ASSERT_TRUE(Draw().HasValue());
    }
    const std::vector<DrawnQuad> icons = QuadsWith(QuadsOf(m_sprites), 0x12c);
    ASSERT_EQ(icons.size(), 1U);
    EXPECT_FLOAT_EQ(icons[0].first.x, 840.0f + 1.6875f * 555.0f);
    EXPECT_FLOAT_EQ(icons[0].first.y, 1080.0f - 1.6875f * 5.0f);
}

INSTANTIATE_TEST_SUITE_P(Maps, GamePetWindowTest, ::testing::Values(Lorencia, Devias));
} // namespace
