// The last step of the audit of step 6: every document of season1 is drawn by some audited frame. A test for each group
// of families plays their shortest scripts on the game's and the front end's scenes, whose every frame is audited
// (support/GuiAudit.h), with a ledger of the documents that drew (support/DocumentLedger.h).
#include "Assets/TextureSets.h"
#include "Chat/ChatBubbles.h"
#include "Chat/ChatRuntime.h"
#include "Combat/DamageNumbers.h"
#include "Social/PersonalShopTitles.h"
#include "Ui/ChatInput.h"
#include "Core/PixelSize.h"
#include "Guild/GuildState.h"
#include "Ui/PanelDialog.h"
#include "Kernel/WorldTextQueue.h"
#include "Render/TextureSlot.h"
#include "Session/CharacterStepHooks.h"
#include "Ui/OldWindows.h"
#include "Player/ItemSetState.h"
#include "Render/PackedColor.h"
#include "Protocol/Messenger/Letters.h"
#include "Ui/PanelRegistry.h"
#include "Ui/SlideBanner.h"
#include "support/Bytes.h"
#include "Input/InputEvent.h"
#include "Input/Key.h"
#include "Quests/QuestState.h"
#include "Render/BlendMode.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Tables/GameData.h"
#include "support/CastleScenes.h"
#include "support/CharacterPackets.h"
#include "support/CharacterScenes.h"
#include "support/ChatScenes.h"
#include "support/ChatScript.h"
#include "support/DialogPresses.h"
#include "support/DocumentLedger.h"
#include "support/EventMaps.h"
#include "support/EventScenes.h"
#include "support/FriendScenes.h"
#include "support/FrontEndScenes.h"
#include "support/FrameDigest.h"
#include "support/FrontEndScripts.h"
#include "support/GoldenDir.h"
#include "support/GuildScenes.h"
#include "support/GuiScenes.h"
#include "support/InventoryScenes.h"
#include "support/NoticeScenes.h"
#include "support/OddBatch.h"
#include "support/ShopScenes.h"
#include "support/SiegeScenes.h"
#include "support/RecordingFrameTarget.h"

#include <glm/ext/vector_float4.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using namespace Client;
using namespace Client::Tests;

constexpr Core::PixelSize Wide{1920, 1080};

// The documents that no script here shows, each with the suite that draws it and why.
const std::map<std::string, std::string, std::less<>> DrawnElsewhere{
    {"mantener", "tests/scenes/test_options_panel_scenes.cpp: it asks to keep a screen change, which needs the "
                 "client's settings, that no audited scene has"},
    {"carta-escribir", "tests/gui/test_season1_friends.cpp: writing a letter builds the hero's portrait from player "
                       "models that no scene loads"}};

// Of a family's recorded states, the ones played: they show every document of the family.
constexpr std::size_t EveryNthState = 6;

// A scene fixture built inside a test body.
template <typename Scene> class InABody : public Scene
{
public:
    using Scene::Scene;
    void TestBody() override {}
    void Begin()
    {
        this->SetUp();
    }
    void End()
    {
        this->TearDown();
    }
};

// The game scene with what the openers reach.
class GameScene final : public InABody<GuiScene>
{
public:
    using GuiScene::Send;

    [[nodiscard]] Kernel::WorldState& Mutable()
    {
        return *m_world;
    }
    [[nodiscard]] const Tables::GameData& Data() const
    {
        return *m_data;
    }
    void Packet(std::vector<std::byte> plain)
    {
        Receive(std::move(plain));
    }
    void Frames(std::string_view label)
    {
        // The packet's step, the step that sees it and one more for what was opened in that one.
        for (int frame = 0; frame < 3; ++frame)
            Run(label);
    }

protected:
    // The letters' portrait asks for the hooks of a character's step, which the scenes' resources leave out, and is
    // built from the world entry's.
    void TheWorld() override
    {
        m_resources->characterStepHooks = &m_stepHooks;
    }
    bool LendsTheWorldEntry() const override
    {
        return true;
    }

private:
    Session::CharacterStepHooks m_stepHooks;
};

class ShopScene final : public InABody<ShopGuiScene>
{
public:
    using ShopGuiScene::OpenByPacket;
    using ShopGuiScene::OpenTheGrid;
    [[nodiscard]] Kernel::WorldState& Mutable()
    {
        return *m_world;
    }
};

// One opener on a game scene of its own.
template <typename Open> void InTheGame(std::string_view label, const Open& open)
{
    SCOPED_TRACE(label);
    GameScene scene;
    scene.Begin();
    open(scene);
    scene.Frames(label);
    scene.End();
}

// A family's recorded states, one in `every`, each on the family's scene cleared before it.
template <typename Scene, typename States> void TheStatesOf(const States& states, std::size_t every)
{
    InABody<Scene> scene;
    scene.Begin();
    for (std::size_t index = 0; index < states.size(); index += every)
    {
        const auto& state = states[index];
        SCOPED_TRACE(state.name);
        // The notices' states clear for themselves.
        if constexpr (requires { scene.Clear(); })
            scene.Clear();
        state.open(scene);
        scene.Run(state.name);
    }
    scene.End();
}

void DrawTheDialogs()
{
    constexpr std::array States{
        "menu-open",          "message-2-rows", "paged-first",  "event-8b-devil-square", "confirm-two-buttons-1-row",
        "question-a8",        "move",           "money-empty",  "answers-3-first-empty", "chaos-mode",
        "confirm-one-button", "jewel-wait",     "panels-yes-no"};
    for (const char* state : States)
    {
        SCOPED_TRACE(state);
        DialogPressScene scene(Wide);
        scene.Begin();
        scene.OpenTheState(state);
        static_cast<void>(scene.Frame(state));
        scene.End();
    }
}

void DrawTheShopWindows()
{
    constexpr std::array Pieces{ShopPiece::Shop,         ShopPiece::Vault,    ShopPiece::Agreement, ShopPiece::Trade,
                                ShopPiece::PersonalShop, ShopPiece::ChaosBox, ShopPiece::Trainer};
    for (const ShopPiece piece : Pieces)
    {
        ShopScene scene;
        scene.Begin();
        scene.OpenByPacket(piece);
        for (int frame = 0; frame < 3; ++frame)
            scene.Run("shop");
        scene.End();
    }
    constexpr std::array Grids{ShopGrid::TrainerBox, ShopGrid::CastleCraft, ShopGrid::OwnShop, ShopGrid::OtherShop};
    for (const ShopGrid grid : Grids)
    {
        ShopScene scene;
        scene.Begin();
        scene.OpenTheGrid(grid);
        for (int frame = 0; frame < 3; ++frame)
            scene.Run("grid");
        scene.End();
    }
}

// The warehouse's keypad over the vault.
void DrawTheKeypad()
{
    ShopScene scene;
    scene.Begin();
    scene.OpenByPacket(ShopPiece::Vault);
    scene.Run("vault");
    scene.Mutable().GameUi().field78abb20 = 4;
    for (int frame = 0; frame < 3; ++frame)
        scene.Run("keypad");
    scene.End();
}

// The balloon over a character of the list, who stands in the world before the list arrives.
void DrawTheBalloons()
{
    FrontEndScene scene(FrontEndScreen::Selection, Wide);
    scene.LendTheWorld();
    scene.Servers().LogIn();
    scene.Start();
    scene.World().Actors()[0].alive = true;
    static_cast<void>(scene.Receive("list", CharacterListBytes({CharacterEntryFields{.slot = 0, .name = "Tejon"}})));
    for (int frame = 0; frame < 3; ++frame)
        scene.Run("front");
}

void DrawTheFrontEnd()
{
    for (const auto reach : {&AtTheTypedAccount, &AtTheRejection, &AtTheLoginEscapeWindow, &AtTheCredits, &AtTheGroup})
    {
        FrontEndScene scene(FrontEndScreen::Login, Wide);
        reach(scene);
        scene.Run("front");
    }
    for (const auto reach :
         {&AtTheSelection, &AtTheNamedCreateWindow, &AtTheSelectionEscapeWindow, &AtTheDeletionNotice})
    {
        FrontEndScene scene(FrontEndScreen::Selection, Wide);
        reach(scene);
        for (int frame = 0; frame < 3; ++frame)
            scene.Run("front");
    }
    DrawTheBalloons();
    for (const FrontEndScreen loading : {FrontEndScreen::Loading, FrontEndScreen::WorldLoading})
    {
        FrontEndScene scene(loading, Wide);
        scene.Start();
        scene.Run("loading");
    }
}

void DrawTheCharacterWindows()
{
    InTheGame("character and pet",
              [](GameScene& scene)
              {
                  Kernel::WorldState& world = scene.Mutable();
                  TheCharacter(world, DarkLordClass);
                  ThePetWindow(world);
                  TheRaven(world);
                  world.Panels().character = 1;
                  world.Panels().delegated.pet = 2;
              });
    InTheGame("raven",
              [](GameScene& scene)
              {
                  Kernel::WorldState& world = scene.Mutable();
                  TheCharacter(world, DarkLordClass);
                  ThePetWindow(world);
                  TheRaven(world);
                  world.Panels().character = 1;
                  world.Panels().delegated.pet = 2;
                  world.States().petWindow.tab = 1;
              });
    InTheGame("quest",
              [](GameScene& scene)
              {
                  TheQuestTables(scene.Mutable());
                  PutTheQuestWindow(scene.Mutable(), *scene.Data().text, Quests::QuestListWindow, 0,
                                    Quests::QuestInProgress, 10, 0);
              });
}

void DrawTheGuildAndTheParty()
{
    for (const std::int32_t step : {0, 1, 2, 3})
    {
        InTheGame("guild",
                  [step](GameScene& scene)
                  {
                      GuildWorldOf guild{scene.Mutable()};
                      JoinTheGuild(guild, MasterStatus, "Alianza", 5);
                      ThreeUnionGuilds(guild);
                      scene.Mutable().States().guild.createStep = step;
                      scene.Mutable().Panels().delegated.guild = step == 0 ? 1 : 0;
                      scene.Mutable().Panels().delegated.secondGuild = 1;
                      scene.Mutable().Panels().delegated.commands = 1;
                  });
    }
    InTheGame("party and duel",
              [](GameScene& scene)
              {
                  // C1 42: a party of one member, number 1 (the list's document).
                  std::vector<std::byte> list = Bytes({0xc1, 29, 0x42, 1, 1, 'T', 'e', 'j', 'o', 'n'});
                  list.resize(29);
                  list[15] = std::byte{1};
                  scene.Packet(std::move(list));
                  scene.Mutable().Duel().active = 1;
              });
    // With its window open and the count the HUD keeps (the life bars' document).
    InTheGame("party window",
              [](GameScene& scene)
              {
                  scene.Mutable().Panels().party = 1;
                  scene.Mutable().Hud().partyCount = 2;
              });
}

// C1 C6 and C2 C7: a letter's row and its body, which opens its window, written by the Dark Knight with nothing worn.
std::vector<std::byte> LetterRow()
{
    constexpr std::size_t Size = 0x50;
    std::vector<std::byte> packet = Bytes({0xc1, Size, 0xc6, 0, 1, 0});
    packet.resize(Size);
    return packet;
}

std::vector<std::byte> LetterBody()
{
    constexpr std::size_t Size = 0x1d;
    std::vector<std::byte> packet(Size);
    const std::vector<std::byte> head = Bytes({0xc2, 0, Size, 0xc7, 1, 0, 1, 0, 0x20});
    std::ranges::copy(head, packet.begin());
    std::fill_n(packet.begin() + 9, Protocol::Messenger::PortraitEquipmentSize, std::byte{0xff});
    for (const int at : {8, 9, 10, 15})
        packet[static_cast<std::size_t>(9 + at)] = std::byte{0};
    packet[9 + 8] = std::byte{0xf8};
    packet[9 + 11] = std::byte{0xf0};
    packet[0x1a] = std::byte{0x0f};
    packet[0x1b] = std::byte{2};
    return packet;
}

void DrawTheOldWindows()
{
    for (const std::int32_t kind : {Ui::FrameCase, Ui::AddFriendCase, Ui::NoticeCase, Ui::ChatCase})
    {
        InTheGame("old window", [kind](GameScene& scene)
                  { static_cast<void>(OpenAnOldWindowIn(scene.Mutable(), kind, 100, 100, "Charla")); });
    }
    InTheGame("a letter from the server",
              [](GameScene& scene)
              {
                  scene.Packet(LetterRow());
                  scene.Packet(LetterBody());
              });
    InTheGame("friends", [](GameScene& scene) { OpenTheFriendsIn(scene.Mutable()); });
}

// The helps (F1's, an item's, a skill's and a stacked item's numbers) and the windows that keys open.
void DrawTheHelps()
{
    InTheGame("F1",
              [](GameScene& scene)
              {
                  static_cast<void>(scene.Play(
                      {.gesture = Gesture::Key, .reference = {320.0f, 100.0f}, .key = Input::Key::F1, .note = ""}));
              });
    InTheGame("skill",
              [](GameScene& scene)
              {
                  constexpr std::uint8_t Skill = 1;
                  scene.Mutable().OwnCharacter().SetSkillAt(0, Skill);
                  scene.Mutable().OwnCharacter().byte6a = 1;
                  static_cast<void>(scene.Play({.gesture = Gesture::Hover, .reference = {320.0f, 462.0f}, .note = ""}));
              });
    InTheGame("options", [](GameScene& scene) { scene.Mutable().GameUi().optionsRequested = true; });
}

void DrawTheStackedItems()
{
    ShopScene scene;
    scene.Begin();
    scene.OpenByPacket(ShopPiece::Vault);
    Kernel::WorldState& world = scene.Mutable();
    constexpr std::uint16_t Potion = 0x1c00;
    PutGridItem(CellsOfGrid(world, ShopGrid::Vault), 0, Potion, 1, 1, 20);
    PutInventoryItem(world, 0, Potion, 1, 1, 20);
    for (int frame = 0; frame < 3; ++frame)
        scene.Run("stacked");
    const GridPlace& place = PlaceOfGrid(ShopGrid::Vault);
    static_cast<void>(
        scene.Play({.gesture = Gesture::Hover,
                    .canvas = Render::Canvas::Right,
                    .reference = {static_cast<float>(place.left) + 10.0f, static_cast<float>(place.top) + 10.0f},
                    .note = ""}));
    scene.End();
}

// The names over the floor and a world text.
void DrawTheNames()
{
    InTheGame("names",
              [](GameScene& scene)
              {
                  const Kernel::ActorState& hero = scene.Mutable().Hero();
                  scene.Packet(Bytes({0xc2, 0x00, 0x10, 0x20, 1, 0x00, 5, hero.cellX + 1, hero.cellY, 0x0f, 0x00, 0x00,
                                      0x00, 44, 0xe0, 0}));
                  Kernel::QueueWorldText(scene.Mutable().WorldTexts(), "Saludos", hero.position);
                  scene.Send({.kind = Input::InputEvent::Kind::KeyDown, .key = Input::Key::AltLeft});
              });
}

// The window list over three chats.
void DrawTheWindowList()
{
    InTheGame("window list",
              [](GameScene& scene)
              {
                  for (const std::int32_t x : {40, 200, 340})
                      OpenAChatIn(scene.Mutable(), x, 80, 1, 3);
                  scene.Frames("chats");
                  static_cast<void>(scene.Play(
                      {.gesture = Gesture::Key, .reference = {5.0f, 5.0f}, .key = Input::Key::F5, .note = ""}));
              });
}

// The guild war's score, the duel's request and the positions window.
void DrawTheGuildsBusiness()
{
    InTheGame("war",
              [](GameScene& scene)
              {
                  GuildWorldOf world{scene.Mutable()};
                  JoinTheGuild(world, MemberStatus, "", 0);
                  Guild::GuildState& guild = scene.Mutable().States().guild;
                  guild.warOn = 1;
                  guild.warTeam = 1;
                  PutGuildText(guild.rival, "Teros");
              });
    InTheGame("duel request",
              [](GameScene& scene)
              {
                  std::vector<std::byte> packet = Bytes({0xc1, 15, 0xac, 0x12, 0x34, 'B', 'r', 'e', 'z', 'a', 'l'});
                  packet.resize(15);
                  scene.Packet(std::move(packet));
              });
    DialogPressScene scene(Wide);
    scene.Begin();
    scene.OpenTheState("panels-yes-no");
    Ui::HookThePanelDialog(scene.World().Panels().delegated.panelDialog, Ui::PanelDialogHooks::GuildPositions);
    static_cast<void>(scene.Frame("positions"));
    scene.End();
}

// The siege skill's help, with the mouse on the icon.
void DrawTheSiegeSkillsHelp()
{
    InABody<SiegeScene> scene;
    scene.Begin();
    for (const SiegeState& state : SiegeStates())
    {
        if (state.piece != SiegePiece::Skill)
            continue;
        SCOPED_TRACE(state.name);
        scene.Clear();
        state.open(scene);
        for (const Render::Canvas canvas : {Render::Canvas::Hud, Render::Canvas::LeftTop, Render::Canvas::Left})
            static_cast<void>(
                scene.Play({.gesture = Gesture::Hover, .canvas = canvas, .reference = {34.0f, 16.0f}, .note = ""}));
    }
    scene.End();
}

// The HUD's notices, the heads, the duel's request and score, a slide and a damage number.
void DrawTheHud()
{
    InTheGame("hud",
              [](GameScene& scene)
              {
                  Kernel::WorldState& world = scene.Mutable();
                  world.Hero().flags78 = 0x200;
                  world.Hud().macroTime = Ui::MacroLockSteps;
                  Social::AddShopTitle(world, world.Hero().key, world.HeroIndex(), "Vendo armas");
                  Chat::ChatBubble& bubble = world.States().chat.bubbles[1];
                  bubble.name = "Zorzal";
                  bubble.nameTime = 100;
                  bubble.owner = world.HeroIndex();
                  world.Duel().active = 1;
                  scene.Packet(NoticePacket(0, "Saludos"));
                  Combat::CreateDamageNumber(world, world.Hero().position, 120, {1.0f, 1.0f, 1.0f}, 20.0f, false);
              });
}

// The inventory's set window, as the mouse over a worn set's name leaves it, with one option in the list.
void DrawTheSetWindow()
{
    InTheGame("set window",
              [](GameScene& scene)
              {
                  Player::ItemSetState& sets = scene.Mutable().ItemSets();
                  sets.byte9304 = 1;
                  sets.list.count9348 = 1;
                  scene.Mutable().Panels().inventory = 1;
              });
}

// A notice sliding over the bar.
void DrawTheSlide()
{
    InTheGame("slide",
              [](GameScene& scene)
              {
                  Ui::SlideQueue& slide = scene.Mutable().Hud().slides.normal;
                  slide.alpha = 205.0f;
                  slide.x = 20;
                  slide.color = Render::PackedColor{0xffffffffU};
                  slide.text = "Saludos a todos";
              });
}

void DrawTheChat()
{
    InABody<ChatScriptScene> scene;
    scene.Begin();
    static_cast<void>(scene.PlayedStretch(scene.MessagesInTheGame()));
    scene.End();
}

void DrawTheLabelsAndTheWorld()
{
    TheStatesOf<EventScene>(EventStates(), EveryNthState);
    TheStatesOf<CastleScene>(CastleStates(), EveryNthState);
    TheStatesOf<SiegeScene>(SiegeStates(), EveryNthState);
    TheStatesOf<NoticeScene>(NoticeStates(), EveryNthState);
}

class TarkanScene : public GuiScene
{
public:
    [[nodiscard]] std::size_t SandsOfTheLastFrame() const
    {
        const RecordedFrame& frame = m_target.frames.back();
        return SandsIn(frame, frame.events.size());
    }
    // The ones drawn before any document of the frame's interface: the HUD's are over them.
    [[nodiscard]] std::size_t SandsUnderTheInterface() const
    {
        const RecordedFrame& frame = m_target.frames.back();
        const auto after = static_cast<std::ptrdiff_t>(frame.sceneEnd.value_or(0));
        const auto firstDocument =
            std::find_if(frame.events.begin() + after, frame.events.end(),
                         [](const FrameEvent& event) { return event.kind == FrameEvent::Kind::GuiFlush; });
        return SandsIn(frame, static_cast<std::size_t>(firstDocument - frame.events.begin()));
    }
    // With a potion in it, whose model is drawn over its document.
    void OpenTheInventory()
    {
        PutInventoryItem(*m_world, 0, 0x1c00, 1, 1, 3);
        m_world->Panels().inventory = 1;
    }
    void LeaveTheBatchOdd(Render::BlendMode blend)
    {
        Tests::LeaveTheBatchOdd(m_target, blend);
    }
    [[nodiscard]] FrameDigest DigestOfTheLastFrame() const
    {
        return DigestOf(m_target.frames.back(), {}, m_cloth->random.State(), *m_world);
    }
    // Whether the last frame drew models after its scene: the inventory's items.
    [[nodiscard]] bool DrewItemsOverTheScene() const
    {
        const RecordedFrame& frame = m_target.frames.back();
        const auto after = static_cast<std::ptrdiff_t>(frame.sceneEnd.value_or(0));
        return std::any_of(frame.events.begin() + after, frame.events.end(), [](const FrameEvent& event)
                           { return event.kind == FrameEvent::Kind::Models && !event.modelVertices.empty(); });
    }

protected:
    std::optional<EntryMap> StartsIn() const override
    {
        constexpr std::uint8_t Tarkan = 8;
        return EntryMap{.map = Tarkan};
    }

private:
    // The quads of the sands from the end of the scene to the event `end`.
    [[nodiscard]] static std::size_t SandsIn(const RecordedFrame& frame, std::size_t end)
    {
        std::size_t sands = 0;
        for (std::size_t index = frame.sceneEnd.value_or(0); index < end; ++index)
        {
            const FrameEvent& event = frame.events[index];
            sands += event.kind == FrameEvent::Kind::Quad && event.texture && IsASand(*event.texture) ? std::size_t{1}
                                                                                                      : std::size_t{0};
        }
        return sands;
    }
    [[nodiscard]] static bool IsASand(Render::TextureSlot slot)
    {
        return std::ranges::any_of(Assets::SandTextureSet,
                                   [slot](const auto& sand) { return sand.slot == slot.value; });
    }
};

TEST(DocumentCoverageTest, TarkansSandsGoWithTheInventoryOpen)
{
    DocumentLedger ledger;
    InABody<TarkanScene> scene;
    scene.Begin();
    ASSERT_FALSE(::testing::Test::HasFatalFailure());

    scene.OpenTheInventory();
    scene.Run("inventory");
    scene.Run("inventory");

    EXPECT_EQ(scene.SandsOfTheLastFrame(), Assets::SandTextureSet.size());
    EXPECT_EQ(scene.SandsUnderTheInterface(), Assets::SandTextureSet.size());
    EXPECT_TRUE(ledger.Drawn().contains("inventario"));
    scene.End();
}

// The world, the sands, the documents and the items' models each set their state: a frame is the same whatever the last
// one left in the batch.
TEST(DocumentCoverageTest, TheGamesFrameIsTheSameWhateverTheLastOneLeft)
{
    const auto frameAfter = [](std::optional<Render::BlendMode> left)
    {
        InABody<TarkanScene> scene;
        scene.Begin();
        scene.OpenTheInventory();
        scene.Run("inventory");
        if (left)
            scene.LeaveTheBatchOdd(*left);
        scene.Run("inventory");
        EXPECT_TRUE(scene.DrewItemsOverTheScene());
        const FrameDigest digest = scene.DigestOfTheLastFrame();
        scene.End();
        return digest;
    };
    const FrameDigest untouched = frameAfter(std::nullopt);

    for (const Render::BlendMode left : OddBlends)
        EXPECT_EQ(frameAfter(left), untouched) << static_cast<int>(left);
}

TEST(DocumentCoverageTest, TheLoginsCreditsAreDocumentsAlone)
{
    DocumentLedger ledger;
    FrontEndScene scene(FrontEndScreen::Login, Wide);
    scene.Start();
    AtTheCredits(scene);

    scene.Run("credits");

    EXPECT_TRUE(ledger.Drawn().contains("creditos"));
}

// A list as the host flushes a document: one quad of `alpha` and then the mark of the first document the ledger
// numbered.
Render::GuiDrawList AListWithAQuadOfAlpha(float alpha)
{
    constexpr float Byte = 255.0f;
    Render::GuiDrawList list;
    const auto draw = [&list](const glm::vec4& color)
    {
        const std::vector<Render::GuiVertex> vertices(4, Render::GuiVertex{.position = {}, .color = color, .uv = {}});
        list.Draw({.mesh = list.AddMesh(vertices, {0, 1, 2, 0, 2, 3}), .texture = {}, .scissor = {}});
    };
    draw({alpha, alpha, alpha, alpha});
    draw({8.0f / Byte, 8.0f / Byte, 248.0f / Byte, 1.0f});
    return list;
}

TEST(DocumentCoverageTest, ADocumentThatShowsNothingDoesNotCountAsDrawn)
{
    DocumentLedger ledger;
    static_cast<void>(DocumentLedger::Marked("unused.rml", "<rml><body></body></rml>"));

    DocumentLedger::Note(AListWithAQuadOfAlpha(0.0f));
    EXPECT_FALSE(ledger.Drawn().contains("unused"));

    DocumentLedger::Note(AListWithAQuadOfAlpha(0.5f));
    EXPECT_TRUE(ledger.Drawn().contains("unused"));
}

// The documents by family of scripts, one test each: together with DrawnElsewhere they are all of season1's
// (TheFamiliesAreEveryDocumentOfSeason1).
using Documents = std::vector<std::string_view>;

const Documents FrontEndAndDialogDocuments{"aviso",          "barra",           "barra-entrada",
                                           "barra-fondo",    "barra-frente",    "barra-medidores",
                                           "cargando",       "cargando-mundo",  "crear",
                                           "crear-fondo",    "creditos",        "cursor",
                                           "dialogo-aviso",  "dialogo-caja",    "dialogo-menu",
                                           "dialogo-mezcla", "dialogo-paneles", "dialogo-pregunta",
                                           "entrada",        "entrada-textos",  "globos-seleccion",
                                           "menu",           "mover",           "seleccion",
                                           "servidores"};
const Documents WindowDocuments{
    "acuerdo", "agregar-amigo", "amigos",          "amigos-barra",  "avisos-centro",  "baul",         "caja",
    "caos",    "carta-leer",    "carta-retrato",   "charla",        "chat",           "chat-entrada", "comercio",
    "duelo",   "entrenador",    "entrenador-caja", "gremio-cargos", "guerra",         "inventario",   "lista-ventanas",
    "marco",   "mensajes",      "teclado",         "tienda",        "tienda-personal"};
const Documents HudAndHelpDocuments{
    "avisos-heroe", "ayuda-conjunto",  "ayuda-habilidad", "ayuda-objeto",   "ayudas",     "carteles",
    "comandos",     "danio",           "duelo-marcador",  "estados",        "globos",     "gremio",
    "gremio-crear", "grillas-numeros", "grupo",           "grupo-lista",    "grupo-vida", "inventario-numeros",
    "macro",        "marquesina",      "mascota",         "mascota-cuervo", "misiones",   "nombres",
    "opciones",     "personaje",       "textos-del-mundo"};
const Documents EventAndSiegeDocuments{
    "asedio-arma",          "asedio-caza",     "asedio-habilidad", "asedio-habilidad-ayuda",
    "asedio-interruptores", "asedio-minimapa", "asedio-puerta",    "asedio-registro",
    "asedio-reloj",         "asedio-senior",   "barras-de-vida",   "cartel-del-mapa",
    "castillo-de-sangre",   "crywolf",         "crywolf-contrato", "evento-cuenta",
    "evento-puntos",        "evento-tiempo",   "fichas",           "plaza-del-diablo"};

void ExpectDrawn(const DocumentLedger& ledger, const Documents& documents)
{
    for (const std::string_view document : documents)
        EXPECT_TRUE(ledger.Drawn().contains(document)) << document << ".rml: no audited frame drew it";
    for (const auto& [document, reason] : DrawnElsewhere)
        EXPECT_FALSE(ledger.Drawn().contains(document)) << document << " is drawn by a scene now: " << reason;
}

TEST(DocumentCoverageTest, TheFrontEndAndTheDialogsDrawTheirDocuments)
{
    DocumentLedger ledger;
    DrawTheFrontEnd();
    DrawTheDialogs();

    ExpectDrawn(ledger, FrontEndAndDialogDocuments);
}

TEST(DocumentCoverageTest, TheWindowsDrawTheirDocuments)
{
    DocumentLedger ledger;
    DrawTheChat();
    DrawTheShopWindows();
    DrawTheKeypad();
    DrawTheGuildsBusiness();
    DrawTheWindowList();
    DrawTheOldWindows();

    ExpectDrawn(ledger, WindowDocuments);
}

TEST(DocumentCoverageTest, TheHudAndTheHelpsDrawTheirDocuments)
{
    DocumentLedger ledger;
    DrawTheHud();
    DrawTheSlide();
    DrawTheHelps();
    DrawTheSetWindow();
    DrawTheStackedItems();
    DrawTheNames();
    DrawTheCharacterWindows();
    DrawTheGuildAndTheParty();

    ExpectDrawn(ledger, HudAndHelpDocuments);
}

TEST(DocumentCoverageTest, TheEventsAndTheSiegeDrawTheirDocuments)
{
    DocumentLedger ledger;
    DrawTheSiegeSkillsHelp();
    DrawTheLabelsAndTheWorld();

    ExpectDrawn(ledger, EventAndSiegeDocuments);
}

TEST(DocumentCoverageTest, TheFamiliesAreEveryDocumentOfSeason1)
{
    std::set<std::string, std::less<>> listed;
    for (const Documents* family :
         {&FrontEndAndDialogDocuments, &WindowDocuments, &HudAndHelpDocuments, &EventAndSiegeDocuments})
        listed.insert(family->begin(), family->end());
    for (const auto& [document, reason] : DrawnElsewhere)
        EXPECT_TRUE(listed.insert(document).second) << document << " is in a family and drawn elsewhere";

    const std::set<std::string, std::less<>> documents =
        DocumentsOf(RepoDataDir().parent_path() / "Interface" / "skins" / "season1");

    ASSERT_GT(documents.size(), 80u);
    EXPECT_EQ(listed, documents);
}
} // namespace
