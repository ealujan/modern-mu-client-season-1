#include "Core/Windows1252.h"
#include "Hud/CharacterView.h"
#include "Hud/GameCharacterHud.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Maps/MapId.h"
#include "Session/SessionContexts.h"
#include "Tables/ItemTable.h"
#include "Tables/SkillTable.h"
#include "Models/LogicalAccess.h"
#include "Math/RoundedMath.h"
#include "Render/SpriteBatch.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Tables/GameData.h"
#include "Hud/GameHud.h"
#include "Session/RuntimeStates.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Audio/SoundId.h"
#include "support/GameHudContexts.h"
#include "support/GoldenDir.h"
#include "support/RecordingTextDrawer.h"
#include "support/TableFiles.h"
#include "support/WindowPanels.h"
#include "Ui/PanelRegistry.h"
#include "Kernel/WindowLayouts.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using Client::Render::PackedColor;

// The character window in the HUD (CL8 milestone 5; 06 § La ventana del personaje): what the turn of 0x5ee2e0 and the
// close button of 0x5f7440 hand to the window's document, with the lab's Text.bmd. The
// name, the stats and the equipment are made up; the rand() counts come from the ASM.
namespace
{
using Client::Crt::CrtRandom;
using Client::Crt::Sprintf;
using Client::Hud::CharacterView;
using Client::Hud::StatKind;
using Client::Kernel::WorldState;
using Client::Math::RoundedSin;
using Client::Models::OwnRecordCloseRandoms;
using Client::Models::SmallLogicalCloseRandoms;
using Client::Render::SpriteBatch;
using Client::Ui::GameHudContext;

constexpr std::uint32_t Seed = 0x0badf00du;
constexpr Client::Core::PixelSize Screen640{640, 480};
constexpr int Own = OwnRecordCloseRandoms;
constexpr int SkillEntry = static_cast<int>(Client::Tables::SkillRecordSize);
// The accesses of a frame without a set: the seven above, 0x5b8b80, the set's first pass and the three below.
constexpr int PlainWindowCloses = 7 + 1 + 1 + 3;
// The HUD with no windows, as in GameHudTest.
constexpr int HudBaseDraws = 19 * Own + 2 * SmallLogicalCloseRandoms + 9;
// The chosen server's code: group 0 (text 540) and number 2, with PvP (text 461).
constexpr std::uint16_t ServerCode = 1;
// The window at (0x1c2, 0): the x of the texts centered in their boxes and of the lines.
constexpr int Left = 0x1c2;
constexpr std::string_view Name = "Probador";

constexpr std::uint8_t WizardClass = 0;
constexpr std::uint8_t KnightClass = 1;
constexpr std::uint8_t GladiatorClass = 3;
constexpr std::uint8_t DarkLordClass = 4;

CrtRandom Advanced(CrtRandom random, int count)
{
    for (int i = 0; i < count; ++i)
        static_cast<void>(random.Next());
    return random;
}

class GameCharacterHudTest : public Client::Tests::GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Client::Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        data = std::move(loaded).Value();
        // As world entry leaves it with a made-up F3 03 and an F3 10 with no items.
        Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
        own.ClearEquipmentForEntry();
        std::memcpy(own.name.data(), Name.data(), Name.size());
        own.level = 50;
        own.experience = 1234;
        own.nextExperience = 5678;
        own.strength = 28;
        own.agility = 20;
        own.vitality = 25;
        own.energy = 10;
        own.leadership = 0;
        own.life = 90;
        own.maxLife = 110;
        own.mana = 20;
        own.maxMana = 30;
        own.attackSpeed = 7;
        own.magicSpeed = 9;
        world.Inventory().ClearForInventoryReply();
        world.Panels().character = 1;
        SetClass(KnightClass);
        Hero().pk = 3;
        sprites.Begin(Screen640);
    }

    Client::Kernel::ActorState& Hero()
    {
        return world.Hero();
    }

    // The class in the record (+0xb) and in the hero (+0x1d4).
    void SetClass(std::uint8_t characterClass)
    {
        world.OwnCharacter().characterClass = characterClass;
        Hero().characterClass = characterClass;
    }

    GameHudContext Context()
    {
        GameHudContext context = Client::Tests::HudContextOf(world, random, sound, sprites, text);
        context.texts = &*data.text;
        context.items = items != nullptr ? items : &data.items->table;
        context.skills = skills != nullptr ? skills : &*data.skills;
        context.worldClock = worldClock;
        context.mouse = mouse;
        context.leftDown = leftDown;
        context.chosenServer = chosenServer;
        return context;
    }

    // The window's turn, keeping in `view` what it hands to its document.
    Client::Core::Expected<void, std::string> Window()
    {
        const Client::Hud::CharacterPorts ports{.show = [this](const CharacterView& shown)
                                                {
                                                    view = shown;
                                                    return std::optional<Client::Kernel::CharacterLayout>();
                                                }};
        GameHudContext context = Context();
        return Client::Hud::DrawTheCharacterWindow(context, &ports);
    }

    std::string TextAt(std::size_t index) const
    {
        return std::string(Client::Ui::TextAt(&*data.text, index).value_or("?"));
    }

    // A composed text as the view holds it, in UTF-8.
    template <typename... Values> std::string Composed(std::size_t index, Values... values) const
    {
        return Client::Core::DecodeWindows1252(Sprintf(TextAt(index), values...));
    }

    WorldState world;
    CrtRandom random{Seed};
    Client::Tests::WindowPanels windowPanels{world, random};
    std::optional<Client::Audio::SoundId> sound;
    SpriteBatch sprites;
    Client::Tests::RecordingTextDrawer text{sprites};
    float worldClock = 0.0f;
    Client::Ui::Point mouse{};
    bool leftDown = false;
    std::optional<std::uint16_t> chosenServer = ServerCode;
    const Client::Tables::ItemTable* items = nullptr;
    const Client::Tables::SkillTable* skills = nullptr;
    Client::Tables::GameData data;
    CharacterView view;
};

// A Dark Knight with no equipment: the 17 texts of its view and their kinds; twelve record closes (the set's first
// pass stops at the empty helm); the corner at 0x78aba14 and 0x78aba18. The window does not look at the map. Their
// places, fonts, colors and boxes are the document's (test_season1_character, the state clase-caballero).
TEST_F(GameCharacterHudTest, TheKnightWindowFillsItsTextsAndRandomsInLorenciaAndDevias)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        world.CurrentMap() = Client::Maps::MapId{map};
        world.Hud().characterX = 0;
        sprites.Begin(Screen640);
        view = CharacterView{};
        random = CrtRandom{Seed};
        const CrtRandom expected = Advanced(random, PlainWindowCloses * Own);

        const auto drawn = Window();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(world.OwnRecordDepth(), 0);
        EXPECT_EQ(world.Hud().characterX, Left);
        EXPECT_EQ(world.Hud().characterY, 0);
        EXPECT_EQ(view.pkLevel, 3);
        EXPECT_EQ(view.name, Name);
        EXPECT_EQ(view.className, "(" + Client::Core::DecodeWindows1252(TextAt(21)) + ")");
        EXPECT_EQ(view.server, Composed(461, std::string_view(TextAt(540)), 2));
        EXPECT_EQ(view.level, Composed(200, 50));
        EXPECT_EQ(view.experience, Composed(201, 1234, 5678));
        EXPECT_EQ(view.pointsLine, Client::Core::DecodeWindows1252(TextAt(1412) + " 0/0 | " + TextAt(1903) + " 0/0"));
        EXPECT_EQ(view.stats[0].text, Composed(202, 28));
        EXPECT_EQ(view.damage, Composed(204, 0, 0));
        EXPECT_EQ(view.stats[1].text, Composed(205, 20));
        EXPECT_EQ(view.defense, Composed(209, 0));
        EXPECT_EQ(view.speed, Composed(64, 7));
        EXPECT_EQ(view.stats[2].text, Composed(210, 25));
        EXPECT_EQ(view.life, Composed(211, 90, 110));
        EXPECT_EQ(view.stats[3].text, Composed(212, 10));
        EXPECT_EQ(view.mana, Composed(213, 20, 30));
        EXPECT_EQ(view.skillDamage, Composed(582, 201));
        EXPECT_EQ(view.letters, Composed(1907, 100, 100));
        for (std::size_t stat = 0; stat < 4; ++stat)
            EXPECT_EQ(view.stats[stat].kind, StatKind::Base) << stat;
        EXPECT_FALSE(view.damageHighlighted);
        EXPECT_FALSE(view.darkLord);
        EXPECT_TRUE(view.magic.empty());
        EXPECT_FALSE(view.pointsShown);
        EXPECT_FALSE(view.closeHelp.shown);
    }
}

// The Dark Lord: the command (+0x20 plus +0x36, added when something is) with one more access, the skill damage with
// energy / 20 and, with points to spend, the banner and five buttons, the second pressed with the button down over it.
TEST_F(GameCharacterHudTest, TheDarkLordAddsTheCommandAndItsButtonsInLorenciaAndDevias)
{
    SetClass(DarkLordClass);
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.leadership = 25;
    own.word36 = 5;
    own.energy = 85;
    own.levelUpPoints = 7;
    mouse = {Left + 125 + 3, 60 + 115 + 3};
    leftDown = true;
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        world.CurrentMap() = Client::Maps::MapId{map};
        sprites.Begin(Screen640);
        view = CharacterView{};
        random = CrtRandom{Seed};
        const CrtRandom expected = Advanced(random, (PlainWindowCloses + 1) * Own);

        const auto drawn = Window();

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(world.OwnRecordDepth(), 0);
        EXPECT_TRUE(view.darkLord);
        EXPECT_EQ(view.className, "(" + Client::Core::DecodeWindows1252(TextAt(24)) + ")");
        EXPECT_EQ(view.skillDamage, Composed(582, 85 / 20 + 200));
        EXPECT_FALSE(view.skillDamageLower);
        EXPECT_TRUE(view.pointsShown);
        EXPECT_EQ(view.points, Composed(217, 7));
        EXPECT_EQ(view.pressed, (std::array<bool, 5>{false, true, false, false, false}));
        EXPECT_EQ(view.stats[4].text, Composed(1170, 30));
        EXPECT_EQ(view.stats[4].kind, StatKind::Added);
    }
}

// Made-up Skill.bmd and Item.bmd for the magic.
struct MagicTables
{
    Client::Tables::SkillTable skills;
    Client::Tables::ItemTable items;
};

MagicTables MagicTablesWith(std::uint8_t skill, std::uint8_t damage, std::uint16_t staff, std::uint8_t durability)
{
    std::vector<std::byte> skillBytes(Client::Tables::SkillTableSize);
    skillBytes[std::size_t{skill} * Client::Tables::SkillRecordSize + 0x21] = std::byte{damage};
    std::vector<std::byte> itemBytes(Client::Tables::ItemTableSize);
    itemBytes[std::size_t{staff} * Client::Tables::ItemRecordSize + 0x2e] = std::byte{durability};
    const auto skillsEncrypted = Client::Tests::EncryptRecords(std::move(skillBytes), Client::Tables::SkillRecordSize);
    const auto itemsEncrypted = Client::Tests::EncryptRecords(std::move(itemBytes), Client::Tables::ItemRecordSize);
    return MagicTables{.skills = Client::Tables::SkillTable(std::span<const std::byte>(skillsEncrypted)),
                       .items = Client::Tables::ItemTable(std::span<const std::byte>(itemsEncrypted))};
}

// The Dark Wizard: the magic of 0x5513d0 with the hero's skill (+0x425 over the record's +0x6c), its Skill.bmd entry
// (60 rand() in between) and, with a staff in the right hand, the bonus of its +0x16 by the durability it has left
// against Item.bmd's +0x2e; bit 0x02 of +0x3c adds 10 to both, not to the bonus's maximum. Without a staff, text 216.
// The speed is the magic's (+0x58) and there is no skill damage.
TEST_F(GameCharacterHudTest, TheWizardShowsTheMagicOfItsSkill)
{
    SetClass(WizardClass);
    constexpr std::uint8_t Skill = 9;
    constexpr std::uint16_t Staff = 0xa05;
    const MagicTables tables = MagicTablesWith(Skill, 20, Staff, 40);
    items = &tables.items;
    skills = &tables.skills;
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.words6c[0] = 0x0000'0900u; // byte +0x6d: skill 9
    Hero().skillIndex = 1;
    own.word5a = 12;
    own.word5c = 30;
    own.speedAdjustBits = 0x02;
    Client::Kernel::ItemState& staff = own.equipment[0];
    staff.id = Staff;
    staff.magicPower = 50;
    staff.durability = 40;
    const CrtRandom expected = Advanced(random, PlainWindowCloses * Own + SkillEntry);

    const auto drawn = Window();

    ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(world.SkillDepths()[Skill], 0);
    // min = 12 + 20 and max = 30 + 20 + 10, plus 10 each; the bonus, (0.5 − 0 · 0.5) · 60.
    EXPECT_EQ(view.magic, Composed(215, 42, 70, 30));
    EXPECT_TRUE(view.skillDamage.empty());
    EXPECT_EQ(view.speed, Composed(64, 9));

    staff.id = 0x0001;
    ASSERT_TRUE(Window().HasValue());
    EXPECT_EQ(view.magic, Composed(216, 42, 70));
}

// The Magic Gladiator with no helm and one of its four armors: the set's five passes and the comparison of the types
// % 512 (17 closes), the defense with the rate (text 207, without +0x60), the magic and the fixed 582 one line lower.
// With another armor it is not a set; with broken boots, the fifth pass stops before comparing.
TEST_F(GameCharacterHudTest, TheGladiatorSetComparesTheArmorTypes)
{
    SetClass(GladiatorClass);
    constexpr std::uint8_t Skill = 9;
    const MagicTables tables = MagicTablesWith(Skill, 20, 0xa05, 40);
    items = &tables.items;
    skills = &tables.skills;
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.words6c[0] = Skill;
    own.word62 = 123;
    const std::array<std::uint16_t, 4> pieces{0x100f, 0x120f, 0x140f, 0x160f};
    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        own.equipment[3 + i].id = pieces[i];
        own.equipment[3 + i].durability = 10;
    }
    const CrtRandom expected = Advanced(random, (PlainWindowCloses + 5) * Own + SkillEntry);

    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(view.defense, Composed(207, 123, 12));
    EXPECT_EQ(view.magic, Composed(216, 20, 30));
    EXPECT_EQ(view.skillDamage, Composed(582, 200));
    EXPECT_TRUE(view.skillDamageLower);

    own.equipment[3].id = 0x1010;
    own.equipment[4].id = 0x1210;
    own.equipment[5].id = 0x1410;
    own.equipment[6].id = 0x1610;
    random = CrtRandom{Seed};
    ASSERT_TRUE(Window().HasValue());
    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(view.defense, Composed(209, 123));

    own.equipment[3].id = 0x100f;
    own.equipment[4].id = 0x120f;
    own.equipment[5].id = 0x140f;
    own.equipment[6].id = 0x160f;
    own.equipment[6].durability = 0;
    random = CrtRandom{Seed};
    ASSERT_TRUE(Window().HasValue());
    EXPECT_EQ(random.State(), Advanced(CrtRandom{Seed}, (PlainWindowCloses + 4) * Own + SkillEntry).State());
    EXPECT_EQ(view.defense, Composed(209, 123));
}

// The other classes compare slots 3 to 6 with the helm's type % 512; with +0x60 and bit 0x2000000 of +0x78, the
// defense adds level / 5 + 50 and carries the rate (text 206).
TEST_F(GameCharacterHudTest, TheKnightSetComparesWithTheHelm)
{
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    for (std::size_t slot = 2; slot <= 6; ++slot)
    {
        own.equipment[slot].id = static_cast<std::uint16_t>(0x0e01 + 0x200 * (slot - 2));
        own.equipment[slot].durability = 5;
    }
    own.word60 = 4;
    own.word62 = 100;
    Hero().flags78 = 0x2000000u;
    const CrtRandom expected = Advanced(random, (PlainWindowCloses + 5) * Own);

    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(random.State(), expected.State());
    EXPECT_EQ(view.defense, Composed(206, 160, 4, 16));
    // And the damage with the same bit: level / 3 + 45 to both.
    EXPECT_EQ(view.damage, Composed(204, 61, 61));
}

// The damage line: two weapons on the Dark Knight highlight it, and with bit 0x400 of +0x78 the agility (plus +0x2c) is
// added to +0x4e and text 203 comes out with the rate.
TEST_F(GameCharacterHudTest, TheDamageLineTakesItsRateAndItsColor)
{
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.equipment[0].id = 0x0001;
    own.equipment[1].id = 0x0002;
    own.word50 = 40;
    own.word52 = 60;
    own.word2c = 0xfffe;
    own.word4e = 3;
    Hero().flags78 = 0x400u;

    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(view.damage, Composed(203, 22, 33, 3 + 18));
    EXPECT_TRUE(view.damageHighlighted);
    // The agility with what the items add, in 16 bits: 20 + 0xfffe = 18, highlighted.
    EXPECT_EQ(view.stats[1].text, Composed(205, 18));
    EXPECT_EQ(view.stats[1].kind, StatKind::Added);
}

// The points line: before level 10, at 0; from 10, +0x44 and +0x46 signed and +0x48 and +0x4a negated. The letters:
// +0x44 · 100 / +0x46 gives 70, 60, 50 or 40; +0x48 past 10 gives 40 (the division by 1, Q-C670).
TEST_F(GameCharacterHudTest, ThePointsLineAndTheLettersFollowTheAddedPoints)
{
    Client::Kernel::OwnCharacterRecord& own = world.OwnCharacter();
    own.level = 9;
    own.addedPoints = 30;
    own.maxAddedPoints = 100;
    ASSERT_TRUE(Window().HasValue());
    EXPECT_EQ(view.pointsLine, Client::Core::DecodeWindows1252(TextAt(1412) + " 0/0 | " + TextAt(1903) + " 0/0"));
    EXPECT_EQ(view.letters, Composed(1907, 60, 100));

    struct Case
    {
        std::uint16_t added;
        std::uint16_t maxAdded;
        std::uint16_t word48;
        int first;
        int second;
    };
    const std::array<Case, 7> cases{{{10, 0, 0, 100, 100},
                                     {11, 200, 11, 70, 40},
                                     {30, 100, 10, 60, 100},
                                     {31, 100, 3, 50, 100},
                                     {50, 100, 0, 50, 100},
                                     {51, 100, 0, 40, 100},
                                     {0xffff, 100, 0, 100, 100}}};
    own.level = 10;
    for (const Case& probe : cases)
    {
        SCOPED_TRACE(probe.added);
        own.addedPoints = probe.added;
        own.maxAddedPoints = probe.maxAdded;
        own.word48 = probe.word48;
        ASSERT_TRUE(Window().HasValue());
        EXPECT_EQ(view.pointsLine, Client::Core::DecodeWindows1252(
                                       TextAt(1412) + " " + std::to_string(static_cast<std::int16_t>(probe.added)) +
                                       "/" + std::to_string(probe.maxAdded) + " | " + TextAt(1903) + " " +
                                       std::to_string(-static_cast<int>(probe.word48)) + "/0"));
        EXPECT_EQ(view.letters, Composed(1907, probe.first, probe.second));
    }
}

// With the mouse over close, the help of text 222; its place and font are the document's (the state cierre-ayuda).
TEST_F(GameCharacterHudTest, TheCloseButtonShowsItsHelp)
{
    mouse = {Left + 25 + 5, 395 + 5};

    ASSERT_TRUE(Window().HasValue());

    EXPECT_TRUE(view.closeHelp.shown);
    EXPECT_EQ(view.closeHelp.text, Client::Core::DecodeWindows1252(TextAt(222)));
}

// The class and the server go in the same place with alphas that add up to 2: 2 minus (float)(sin(T · 0.001f) + 1),
// and that, exact in the view (the document clamps them as the batch did). Without PvP (number 1 of group 0), text 460.
TEST_F(GameCharacterHudTest, TheClassAndTheServerFadeIntoEachOther)
{
    worldClock = 1000.0f;
    chosenServer = std::uint16_t{0};

    ASSERT_TRUE(Window().HasValue());

    EXPECT_EQ(view.server, Composed(460, std::string_view(TextAt(540)), 1));
    const auto alpha = static_cast<float>(RoundedSin(1000.0 * static_cast<double>(0.001f)) + 1.0);
    EXPECT_FLOAT_EQ(view.classAlpha, static_cast<float>(2.0 - static_cast<double>(alpha)));
    EXPECT_FLOAT_EQ(view.serverAlpha, alpha);
    EXPECT_GT(view.serverAlpha, 1.0f);
}

// What the original reads and MuRet does not have stops with its address, after the earlier rand(): without the
// chosen server, after the first access; with +0x46 at 0 and +0x44 above 10, the division at 0x5f08ac.
TEST_F(GameCharacterHudTest, WhatMuRetDoesNotHaveStopsWithItsAddress)
{
    chosenServer.reset();
    const CrtRandom afterFirst = Advanced(random, Own);
    const auto noServer = Window();
    ASSERT_FALSE(noServer.HasValue());
    EXPECT_NE(noServer.Error().find("0x5ee629"), std::string::npos);
    EXPECT_EQ(random.State(), afterFirst.State());

    chosenServer = ServerCode;
    world.OwnCharacter().addedPoints = 11;
    world.OwnCharacter().maxAddedPoints = 0;
    const auto zero = Window();
    ASSERT_FALSE(zero.HasValue());
    EXPECT_NE(zero.Error().find("0x5f08ac"), std::string::npos);
    EXPECT_EQ(world.OwnRecordDepth(), 0);
}

// The base state plus the window's closes, with no stop.
TEST_F(GameCharacterHudTest, TheHudWithTheCharacterOpenSpendsItsRandomsInLorenciaAndDevias)
{
    for (const std::int32_t map : {0, 2})
    {
        SCOPED_TRACE(map);
        world.CurrentMap() = Client::Maps::MapId{map};
        random = CrtRandom{Seed};
        sprites.Begin(Screen640);
        const CrtRandom expected = Advanced(random, HudBaseDraws + PlainWindowCloses * Own);
        int shown = 0;
        world.States().characterPorts.show = [&shown](const CharacterView&)
        {
            ++shown;
            return std::optional<Client::Kernel::CharacterLayout>();
        };

        GameHudContext context = Context();
        const auto drawn = Client::Hud::DrawTheHud(context, Client::Session::HudModuleStatesOf(context.world));

        ASSERT_TRUE(drawn.HasValue()) << drawn.Error();
        EXPECT_EQ(random.State(), expected.State());
        EXPECT_EQ(world.OwnRecordDepth(), 0);
        EXPECT_EQ(shown, 1);
    }
}
} // namespace
