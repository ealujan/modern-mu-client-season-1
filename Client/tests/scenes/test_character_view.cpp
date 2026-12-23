#include "Chat/GameChat.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/CrtRandom.h"
#include "Crt/SprintfFormat.h"
#include "Hud/CharacterDrawing.h"
#include "Hud/CharacterView.h"
#include "Hud/GameCharacterHud.h"
#include "Hud/GameUi.h"
#include "Items/InventoryMoves.h"
#include "Input/InputState.h"
#include "Kernel/HudState.h"
#include "Kernel/MouseState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WorldState.h"
#include "Protocol/Outgoing.h"
#include "Protocol/Player/LevelUpPoint.h"
#include "Session/SessionContexts.h"
#include "Tables/GameData.h"
#include "Tables/ItemTable.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Render/CanvasTransform.h"
#include "Ui/GameUiContext.h"
#include "Ui/UiCanvas.h"
#include "support/CharacterScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/RegisteredPanel.h"
#include "support/SameBytes.h"
#include "support/UiInput.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The character window's view (character family Task 4): what its turn reads of the game as plain data, drawn by the
// ported CharacterDrawing as recorded before the split, and its step on the layout.
namespace
{
using Client::Crt::Sprintf;
using Client::Hud::CharacterPorts;
using Client::Hud::CharacterView;
using Client::Hud::StatKind;
using Client::Kernel::CharacterLayout;
using Client::Tests::CharacterScene;
using Client::Tests::FamilyState;
using Client::Tests::FamilyWindow;
using Client::Tests::RecordedCase;

std::filesystem::path DataOf(std::string_view name)
{
    return std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "character" / name;
}

FamilyState StateOf(std::string_view name)
{
    for (FamilyState& state : Client::Tests::CharacterStates())
    {
        if (state.name == name)
            return std::move(state);
    }
    ADD_FAILURE() << "no state " << name;
    return {};
}

class CharacterViewTest : public Client::Tests::GoldenDataTest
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

    // The view the window's turn hands to its document in `state`.
    CharacterView ViewOf(std::string_view state) const
    {
        CharacterScene scene(m_data);
        scene.sprites.Begin({1920, 1080});
        StateOf(state).setUp(scene);
        CharacterView seen;
        const CharacterPorts ports{.show = [&seen](const CharacterView& view) -> std::optional<CharacterLayout>
                                   {
                                       seen = view;
                                       return std::nullopt;
                                   }};
        Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);
        const auto drawn = Client::Hud::DrawTheCharacterWindow(context, &ports);
        EXPECT_TRUE(drawn.HasValue()) << drawn.Error();
        return seen;
    }

    // Text.bmd's text `index` with `values`, as the window composes it.
    template <typename... Values> std::string Composed(std::size_t index, Values... values) const
    {
        const std::string format(Client::Ui::TextAt(&*m_data.text, index).value_or("?"));
        return Client::Core::DecodeWindows1252(Sprintf(format, values...));
    }

    std::string Text(std::size_t index) const
    {
        return std::string(Client::Ui::TextAt(&*m_data.text, index).value_or("?"));
    }

    Client::Tables::GameData m_data;
};

TEST_F(CharacterViewTest, TheViewHoldsWhatTheWindowDraws)
{
    const CharacterView knight = ViewOf("clase-caballero");
    EXPECT_EQ(knight.pkLevel, 3);
    EXPECT_EQ(knight.name, "Probador");
    EXPECT_EQ(knight.className, "(" + Client::Core::DecodeWindows1252(Text(21)) + ")");
    EXPECT_EQ(knight.server, Composed(461, std::string_view(Text(540)), 2));
    EXPECT_EQ(knight.level, Composed(200, 50u));
    EXPECT_EQ(knight.experience, Composed(201, 1234u, 5678u));
    EXPECT_EQ(knight.pointsLine, Client::Core::DecodeWindows1252(Text(1412) + " 0/0 | " + Text(1903) + " 0/0"));
    EXPECT_EQ(knight.stats[0].text, Composed(202, 28u));
    EXPECT_EQ(knight.stats[1].text, Composed(205, 20u));
    EXPECT_EQ(knight.stats[2].text, Composed(210, 25u));
    EXPECT_EQ(knight.stats[3].text, Composed(212, 10u));
    EXPECT_TRUE(knight.stats[4].text.empty());
    EXPECT_EQ(knight.damage, Composed(204, 12u, 18u));
    EXPECT_FALSE(knight.damageHighlighted);
    EXPECT_EQ(knight.defense, Composed(209, 40u));
    EXPECT_EQ(knight.speed, Composed(64, 7u));
    EXPECT_EQ(knight.life, Composed(211, 90u, 110u));
    EXPECT_EQ(knight.mana, Composed(213, 20u, 30u));
    EXPECT_TRUE(knight.magic.empty());
    EXPECT_EQ(knight.skillDamage, Composed(582, 201u));
    EXPECT_FALSE(knight.skillDamageLower);
    EXPECT_EQ(knight.letters, Composed(1907, 100, 100));
    EXPECT_FALSE(knight.pointsShown);
    EXPECT_FALSE(knight.closeHelp.shown);
}

TEST_F(CharacterViewTest, TheViewTellsTheClassesApart)
{
    constexpr std::array<std::string_view, 5> Classes{"mago", "caballero", "elfa", "gladiador", "senor"};
    for (std::size_t heroClass = 0; heroClass < Classes.size(); ++heroClass)
    {
        SCOPED_TRACE(Classes[heroClass]);
        const CharacterView plain = ViewOf(std::format("clase-{}", Classes[heroClass]));
        const CharacterView added = ViewOf(std::format("sumado-{}", Classes[heroClass]));
        const bool darkLord = heroClass == 4;
        EXPECT_EQ(plain.darkLord, darkLord);
        EXPECT_EQ(plain.magic.empty(), heroClass != 0 && heroClass != 3);
        EXPECT_EQ(plain.skillDamage.empty(), heroClass == 0 || heroClass == 2);
        EXPECT_EQ(plain.skillDamageLower, heroClass == 3);
        EXPECT_EQ(plain.stats[4].text.empty(), !darkLord);
        for (std::size_t stat = 0; stat < (darkLord ? 5u : 4u); ++stat)
        {
            EXPECT_EQ(plain.stats[stat].kind, StatKind::Base) << stat;
            EXPECT_EQ(added.stats[stat].kind, StatKind::Added) << stat;
        }
    }
    EXPECT_TRUE(ViewOf("danio-resaltado").damageHighlighted);
    for (std::size_t button = 0; button < 5; ++button)
    {
        SCOPED_TRACE(button);
        const CharacterView view = ViewOf(button == 4 ? "boton-4-senor" : std::format("boton-{}", button));
        EXPECT_TRUE(view.pointsShown);
        EXPECT_EQ(view.points, Composed(217, 5u));
        for (std::size_t other = 0; other < view.pressed.size(); ++other)
            EXPECT_EQ(view.pressed[other], other == button) << other;
    }
    EXPECT_FALSE(ViewOf("boton-0-sin-apretar").pressed[0]);
    const CharacterView help = ViewOf("cierre-ayuda");
    EXPECT_TRUE(help.closeHelp.shown);
    EXPECT_EQ(help.closeHelp.text, Client::Core::DecodeWindows1252(Text(222)));
}

// The view alone draws the window: every state at both sizes gives the quads, the hand-off and what is left behind
// that were recorded before the split.
TEST_F(CharacterViewTest, TheSplitDrawsTheSameCharacter)
{
    ASSERT_FALSE(Client::Tests::RecordingGuiData()) << "test_character_family_scenes records";
    std::vector<RecordedCase> drawn;
    std::vector<std::string> after;
    for (const FamilyState& state : Client::Tests::CharacterStates())
    {
        for (const Client::Core::PixelSize screen : Client::Tests::FamilyScreens)
        {
            const Client::Tests::FamilyDraw throughThePort =
                [](CharacterScene& scene) -> Client::Core::Expected<void, std::string>
            {
                const CharacterPorts ports{.show = [&scene](const CharacterView& view) -> std::optional<CharacterLayout>
                                           {
                                               const auto& hud = scene.world.Hud();
                                               Client::Hud::DrawTheCharacterWindowFrom(
                                                   view, hud.characterX, hud.characterY, scene.sprites, scene.text);
                                               return std::nullopt;
                                           }};
                Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);
                const Client::Ui::HudCanvasScope right(context, Client::Render::Canvas::Right);
                return Client::Hud::DrawTheCharacterWindow(context, &ports);
            };
            Client::Tests::FamilyDrawn result = Client::Tests::DrawnFamilyState(m_data, state, screen, throughThePort);
            ASSERT_TRUE(result.drawn) << state.name << ": " << result.error;
            drawn.push_back(std::move(result.quads));
            after.push_back(std::move(result.after));
        }
    }
    const std::vector<RecordedCase> quads = Client::Tests::ReadRecordedCases(DataOf("quads.txt"));
    std::vector<RecordedCase> handOffs = Client::Tests::ReadRecordedCases(DataOf("handoff.txt"));
    std::erase_if(handOffs, [](const RecordedCase& recorded)
                  { return recorded.name.starts_with("in ") || recorded.name.starts_with("out "); });
    ASSERT_EQ(quads.size(), drawn.size());
    ASSERT_EQ(handOffs.size(), drawn.size());
    for (std::size_t index = 0; index < drawn.size(); ++index)
    {
        SCOPED_TRACE(
            std::format("{} on {} x {}", drawn[index].name, drawn[index].screen.width, drawn[index].screen.height));
        EXPECT_EQ(quads[index].name, drawn[index].name);
        Client::Tests::ExpectTheSameVertices(drawn[index].vertices, quads[index].vertices);
        EXPECT_EQ(drawn[index].handOff, quads[index].handOff);
        EXPECT_EQ(drawn[index].handOff, handOffs[index].handOff);
    }
    for (const std::string& differ : Client::Tests::CompareOrRecord(DataOf("after.txt"), after))
        ADD_FAILURE() << differ;
}

TEST_F(CharacterViewTest, TextsComeComposedInUtf8)
{
    const CharacterView view = ViewOf("acentos");

    EXPECT_EQ(view.name, "Ra\xc3\xbal\xc3\xb1");
    EXPECT_EQ(view.className, "(Caballero Oscuro \xc3\xa9\xc3\xb3\xc3\xb1)");
}

TEST_F(CharacterViewTest, EachPkLevelHasItsKind)
{
    for (std::uint8_t pk = 0; pk <= 7; ++pk)
    {
        CharacterScene scene(m_data);
        scene.sprites.Begin({1920, 1080});
        Client::Tests::TheCharacter(scene.world);
        scene.world.Hero().pk = pk;
        std::optional<std::uint8_t> level;
        const CharacterPorts ports{.show = [&level](const CharacterView& view) -> std::optional<CharacterLayout>
                                   {
                                       level = view.pkLevel;
                                       return std::nullopt;
                                   }};
        Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);

        ASSERT_TRUE(Client::Hud::DrawTheCharacterWindow(context, &ports).HasValue());

        ASSERT_TRUE(level.has_value());
        EXPECT_EQ(*level, std::min<std::uint8_t>(pk, 6)) << static_cast<int>(pk);
    }
}

TEST_F(CharacterViewTest, TheFadeAlphasAreTheOriginals)
{
    // The two alphas' bits at the clocks 4000, 0 and 1000 (fundido-0 to 2). At 4000 the class's passes 1 and at 1000
    // the server's does (Q-C677): the batch clamps them, so the recorded quads do not hold them.
    struct Fade
    {
        std::uint32_t server;
        std::uint32_t heroClass;
    };
    constexpr std::array<Fade, 3> Fades{Fade{0x3e7908bcu, 0x3fe0dee8u}, Fade{0x3f800000u, 0x3f800000u},
                                        Fade{0x3febb552u, 0x3e225570u}};
    for (std::size_t fade = 0; fade < Fades.size(); ++fade)
    {
        SCOPED_TRACE(fade);
        const CharacterView view = ViewOf(std::format("fundido-{}", fade));

        EXPECT_EQ(std::bit_cast<std::uint32_t>(view.serverAlpha), Fades[fade].server);
        EXPECT_EQ(std::bit_cast<std::uint32_t>(view.classAlpha), Fades[fade].heroClass);
    }
    EXPECT_GT(ViewOf("fundido-0").classAlpha, 1.0f);
    EXPECT_GT(ViewOf("fundido-2").serverAlpha, 1.0f);
}

// A UI step with the character open, its corner at (450, 0), points to spend and the set tables empty.
class SteppingTheLayout
{
public:
    explicit SteppingTheLayout(const Client::Tables::GameData& data)
    {
        Client::Tests::TheCharacter(world);
        world.OwnCharacter().levelUpPoints = 5;
        world.Panels().delegated.pet = 1;
        world.Hud().characterX = 0x1c2;
        world.Hud().characterY = 0;
        items = &data.items->table;
    }

    // One click at (x, y), and what it sent.
    [[nodiscard]] std::vector<Client::Protocol::Outgoing> ClickAt(std::int32_t x, std::int32_t y)
    {
        std::vector<Client::Protocol::Outgoing> sent;
        const Client::Chat::GameChatContext chat{.world = world,
                                                 .chat = world.States().chat,
                                                 .random = random,
                                                 .send = [&sent](Client::Protocol::Outgoing packet)
                                                 { sent.push_back(std::move(packet)); }};
        const Client::Items::InventoryServices inventory{.items = items};
        const Client::Tests::RegisteredPanel<Client::Hud::HudPanels> panels(
            world, Client::Session::HudModuleStatesOf(world), random, items, nullptr);
        Client::Input::InputState input;
        Client::Tests::MoveMouse(input, x, y);
        Client::Kernel::LatchTheLeftButton(world.Mouse(), true, true);
        const auto stepped = Client::Hud::StepTheGameUi(Client::Ui::GameUiContext{.world = world,
                                                                                  .random = random,
                                                                                  .input = input,
                                                                                  .mouseX = x,
                                                                                  .mouseY = y,
                                                                                  .chat = &chat,
                                                                                  .inventory = &inventory},
                                                        Client::Session::HudModuleStatesOf(world));
        EXPECT_TRUE(stepped.HasValue()) << stepped.Error();
        return sent;
    }

    Client::Kernel::WorldState world;
    Client::Crt::CrtRandom random{CharacterScene::Seed};
    const Client::Tables::ItemTable* items = nullptr;
};

TEST_F(CharacterViewTest, AMovedLayoutMovesTheClicksAndThePressedLook)
{
    // Button 0 ten units lower: its rows are 125 to 148 in place of 115 to 138.
    constexpr std::int32_t Moved = 125;
    const auto spent = Client::Protocol::Player::WriteLevelUpPoint(0);
    SteppingTheLayout outside(m_data);
    outside.world.Hud().characterLayout.points[0].top = Moved;
    EXPECT_TRUE(outside.ClickAt(580, 117).empty());

    SteppingTheLayout inside(m_data);
    inside.world.Hud().characterLayout.points[0].top = Moved;
    const std::vector<Client::Protocol::Outgoing> sent = inside.ClickAt(580, 145);
    ASSERT_EQ(sent.size(), 1u);
    EXPECT_TRUE(Client::Tests::SameBytes(sent[0].packet.Bytes(), spent.packet.Bytes()));

    for (const std::int32_t y : {117, 145})
    {
        CharacterScene scene(m_data);
        scene.sprites.Begin({640, 480});
        StateOf("boton-0").setUp(scene);
        scene.mouse = Client::Ui::Point{580, y};
        scene.world.Hud().characterLayout.points[0].top = Moved;
        CharacterView seen;
        const CharacterPorts ports{.show = [&seen](const CharacterView& view) -> std::optional<CharacterLayout>
                                   {
                                       seen = view;
                                       return std::nullopt;
                                   }};
        Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);

        ASSERT_TRUE(Client::Hud::DrawTheCharacterWindow(context, &ports).HasValue());

        EXPECT_EQ(seen.pressed[0], y == 145) << y;
    }
}

TEST_F(CharacterViewTest, AMovedCloseAndANarrowedWindowMoveTheClicksAndTheHelp)
{
    // The close button 75 right of its place: 550 to 573 in place of 475 to 498.
    constexpr std::int32_t MovedLeft = 100;
    for (const std::int32_t x : {485, 560})
    {
        SCOPED_TRACE(x);
        SteppingTheLayout step(m_data);
        step.world.Hud().characterLayout.close.left = MovedLeft;
        static_cast<void>(step.ClickAt(x, 405));
        EXPECT_EQ(step.world.Panels().character == 0, x == 560);

        CharacterScene scene(m_data);
        scene.sprites.Begin({640, 480});
        Client::Tests::TheCharacter(scene.world);
        scene.mouse = Client::Ui::Point{x, 405};
        scene.world.Hud().characterLayout.close.left = MovedLeft;
        CharacterView seen;
        const CharacterPorts ports{.show = [&seen](const CharacterView& view) -> std::optional<CharacterLayout>
                                   {
                                       seen = view;
                                       return std::nullopt;
                                   }};
        Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);
        ASSERT_TRUE(Client::Hud::DrawTheCharacterWindow(context, &ports).HasValue());
        EXPECT_EQ(seen.closeHelp.shown, x == 560);
    }
    // At (600, 300) the mouse is over the window of 190, not over one of 100.
    for (const std::int32_t width : {190, 100})
    {
        SCOPED_TRACE(width);
        SteppingTheLayout step(m_data);
        step.world.Hud().characterLayout.window.width = width;
        static_cast<void>(step.ClickAt(600, 300));
        EXPECT_EQ(step.world.GameUi().mouseOnUi != 0, width == 190);
    }
}

// The layout the document's zones give is the one the next turn and the step read; without zones it stays.
TEST_F(CharacterViewTest, TheDocumentsLayoutIsKept)
{
    CharacterScene scene(m_data);
    scene.sprites.Begin({640, 480});
    Client::Tests::TheCharacter(scene.world);
    CharacterLayout moved;
    moved.window.left = 300;
    bool answers = true;
    const CharacterPorts ports{.show = [&](const CharacterView&) -> std::optional<CharacterLayout>
                               { return answers ? std::optional(moved) : std::nullopt; }};
    Client::Ui::GameHudContext context = Client::Tests::CharacterContextOf(scene);

    ASSERT_TRUE(Client::Hud::DrawTheCharacterWindow(context, &ports).HasValue());
    EXPECT_EQ(scene.world.Hud().characterX, 0x1c2);
    EXPECT_EQ(scene.world.Hud().characterLayout, moved);
    answers = false;
    ASSERT_TRUE(Client::Hud::DrawTheCharacterWindow(context, &ports).HasValue());
    EXPECT_EQ(scene.world.Hud().characterX, 300);
    EXPECT_EQ(scene.world.Hud().characterLayout, moved);
}
} // namespace
