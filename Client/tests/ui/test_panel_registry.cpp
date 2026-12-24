#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Input/InputState.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/ISoundRequests.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Maps/MapId.h"
#include "Ui/Dialogs.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Audio/SoundId.h"

#include <glm/ext/vector_float3.hpp>
#include <gtest/gtest.h>

#include <cstdint>
#include <functional>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// The panel registry (CL8 milestone 1; 06 § HUD y ventanas, "Los paneles"), against the ASM of 0x659290, 0x659860,
// 0x6599a0, 0x65cae0, 0x657ab0, 0x657880 and 0x5bb8d0. What is checked is how many rand() each path draws: only the
// trade (0x20) and NPC shop (0x10000) queries draw one.
namespace
{
using Client::Crt::CrtRandom;
using namespace Client::Ui;

constexpr std::uint32_t Seed = 1;

int DrawsSince(const CrtRandom& random)
{
    CrtRandom reference(Seed);
    for (int draws = 0; draws <= 20'000; ++draws)
    {
        if (reference.State() == random.State())
            return draws;
        static_cast<void>(reference.Next());
    }
    return -1;
}

class RecordingSounds final : public Client::Kernel::ISoundRequests
{
public:
    void Request(Client::Audio::SoundId id, std::optional<glm::vec3> /*origin*/, bool /*loop*/) override
    {
        ids.push_back(id.Value());
    }
    void Stop(Client::Audio::SoundId /*id*/, bool /*rewind*/) override {}
    void SetEffectsVolume(std::uint8_t /*level*/) override {}

    std::vector<std::int32_t> ids;
};

// A module's panel whose answers are the test's; without one, IPanel's.
class HookedPanel final : public IPanel
{
public:
    [[nodiscard]] Client::Core::Expected<void, std::string> Opened(PanelId id, std::uint32_t auxiliary,
                                                                   const GameUiContext* frame) override
    {
        return opened ? opened(id) : IPanel::Opened(id, auxiliary, frame);
    }
    [[nodiscard]] Client::Core::Expected<bool, std::string> Closing(PanelId id, bool aux) override
    {
        return closing ? closing(id, aux) : IPanel::Closing(id, aux);
    }
    [[nodiscard]] Client::Core::Expected<void, std::string> Step(PanelId id, const GameUiContext& frame) override
    {
        return step ? step(id) : IPanel::Step(id, frame);
    }

    std::function<Client::Core::Expected<void, std::string>(PanelId)> opened;
    std::function<Client::Core::Expected<bool, std::string>(PanelId, bool)> closing;
    std::function<Client::Core::Expected<void, std::string>(PanelId)> step;
};

// The registry over a world with its chaos box empty and the sounds recorded.
struct Tested
{
    Tested()
    {
        world->SoundRequests() = &recorder;
        for (auto& item : world->NpcGrids().chaosBox)
            item.id = 0xffff;
    }

    void Register(PanelId ids, IPanel& panel) const
    {
        world->PanelTable().Register(ids, panel);
    }

    std::unique_ptr<Client::Kernel::WorldState> world = std::make_unique<Client::Kernel::WorldState>();
    Client::Session::RuntimeStates& runtime = world->States();
    CrtRandom random{Seed};
    PanelState& state = world->Panels();
    DialogState& dialogs = world->Dialogs();
    RecordingSounds recorder;
    std::vector<std::int32_t>& sounds = recorder.ids;
    PanelRegistry panels{*world, random};
};

TEST(PanelRegistryTest, OnlyTheTradeAndTheNpcShopQueriesDrawOneRandomEach)
{
    for (PanelId id = 1; id <= 0x40000000u; id <<= 1)
    {
        Tested tested;
        EXPECT_FALSE(tested.panels.IsOpen(id)) << std::hex << id;
        const int expected = id == TradePanel || id == NpcShopPanel ? 1 : 0;
        EXPECT_EQ(DrawsSince(tested.random), expected) << std::hex << id;
    }
}

TEST(PanelRegistryTest, AProtectedQueryInsideAnOpenAccessDoesNotDraw)
{
    Tested tested;
    tested.state.tradeDepth = 1;
    tested.state.trade = 1;
    EXPECT_TRUE(tested.panels.IsOpen(TradePanel));
    EXPECT_EQ(DrawsSince(tested.random), 0);
    EXPECT_EQ(tested.state.tradeDepth, 1);
}

TEST(PanelRegistryTest, EachIdReadsItsOwnState)
{
    Tested tested;
    PanelState& state = tested.state;
    state.overlayMode = 3;
    EXPECT_FALSE(tested.panels.IsOpen(MovePanel));
    state.overlayMode = MoveOverlayMode;
    EXPECT_TRUE(tested.panels.IsOpen(MovePanel));
    state.personalShop = 1;
    EXPECT_TRUE(tested.panels.IsOpen(PersonalShopPanel));
    EXPECT_TRUE(tested.panels.IsOpen(OtherShopPanel));
    state.eventNpc = 1;
    EXPECT_TRUE(tested.panels.IsOpen(EventNpcPanel));
    EXPECT_FALSE(tested.panels.IsOpen(SecondEventNpcPanel));
    state.eventNpcKind = 1;
    EXPECT_FALSE(tested.panels.IsOpen(EventNpcPanel));
    EXPECT_TRUE(tested.panels.IsOpen(SecondEventNpcPanel));
    state.delegated.siegeWeapon = 2;
    EXPECT_FALSE(tested.panels.IsOpen(SiegeWeaponPanel));
    EXPECT_TRUE(tested.panels.IsOpen(SecondSiegeWeaponPanel));
    state.delegated.trainer = -1;
    EXPECT_FALSE(tested.panels.IsOpen(TrainerPanel));
    state.delegated.quest = 2;
    EXPECT_TRUE(tested.panels.IsOpen(QuestPanel));
    EXPECT_FALSE(tested.panels.IsOpen(ClosedPanel));
    // 0x420cc0 compares 0x723911 with 2.
    state.delegated.pet = 1;
    EXPECT_FALSE(tested.panels.IsOpen(PetPanel));
    state.delegated.pet = 2;
    EXPECT_TRUE(tested.panels.IsOpen(PetPanel));
}

TEST(PanelRegistryTest, AnyPanelStopsAtTheFirstOpenOne)
{
    Tested closed;
    EXPECT_FALSE(closed.panels.IsOpen(AnyPanel));
    EXPECT_EQ(DrawsSince(closed.random), 2);

    // The party (4) comes before the trade (0x20): it does not reach the queries that draw.
    Tested party;
    party.state.party = 1;
    EXPECT_TRUE(party.panels.IsOpen(AnyPanel));
    EXPECT_EQ(DrawsSince(party.random), 0);

    // The inventory comes after both.
    Tested inventory;
    inventory.state.inventory = 1;
    EXPECT_TRUE(inventory.panels.IsOpen(AnyPanel));
    EXPECT_EQ(DrawsSince(inventory.random), 2);
}

TEST(PanelRegistryTest, OpeningTheInventoryDrawsFourAndSoundsTwice)
{
    Tested tested;
    const auto opened = tested.panels.Open(InventoryPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(tested.state.inventory, 1);
    // CanOpen: 0x10000 and 0x20; 0x657ab0's mask: 0x20 and 0x10000.
    EXPECT_EQ(DrawsSince(tested.random), 4);
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
}

TEST(PanelRegistryTest, ClosingTheInventoryDrawsTwoAndClearsItsGlobals)
{
    Tested tested;
    tested.state.inventory = 1;
    tested.state.field78abb04 = 5;
    tested.state.field78abb09 = 1;
    tested.state.repairMode = 2;
    const auto closed = tested.panels.Close(InventoryPanel);
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    EXPECT_TRUE(closed.Value());
    EXPECT_EQ(tested.state.inventory, 0);
    EXPECT_EQ(tested.state.field78abb04, 0);
    EXPECT_EQ(tested.state.field78abb09, 0);
    EXPECT_EQ(tested.state.repairMode, 0);
    // 0x11d9e0 queries the trade and the NPC shop.
    EXPECT_EQ(DrawsSince(tested.random), 2);
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
}

TEST(PanelRegistryTest, AnItemOnTheCursorKeepsTheInventoryOpen)
{
    Tested tested;
    tested.state.inventory = 1;
    tested.world->Cursor().count = 1;
    const auto closed = tested.panels.Close(InventoryPanel);
    ASSERT_TRUE(closed.HasValue());
    EXPECT_TRUE(closed.Value());
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(DrawsSince(tested.random), 0);
    EXPECT_EQ(tested.sounds.size(), 2u);
}

TEST(PanelRegistryTest, ClosingAClosedPanelDoesNothing)
{
    Tested tested;
    const auto closed = tested.panels.Close(InventoryPanel);
    ASSERT_TRUE(closed.HasValue());
    EXPECT_FALSE(closed.Value());
    EXPECT_TRUE(tested.sounds.empty());
}

TEST(PanelRegistryTest, OpeningAnOpenPanelDoesNotAsk)
{
    Tested tested;
    tested.state.inventory = 1;
    const auto opened = tested.panels.Open(InventoryPanel);
    ASSERT_TRUE(opened.HasValue());
    EXPECT_FALSE(opened.Value());
    EXPECT_EQ(DrawsSince(tested.random), 0);
    EXPECT_TRUE(tested.sounds.empty());
}

TEST(PanelRegistryTest, CanOpenNeedsNoDialogOrThePanelFriendlyOne)
{
    Tested tested;
    tested.dialogs.current = EscapeMenuDialog;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
    tested.dialogs.current = PanelFriendlyDialog;
    EXPECT_TRUE(tested.panels.CanOpen(InventoryPanel));
    tested.dialogs.current = 0;
    tested.state.field78abb00 = 3;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
    tested.state.field78abb00 = 0;
    tested.state.delegated.quest = 1;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
    tested.state.delegated.quest = 2;
    EXPECT_TRUE(tested.panels.CanOpen(InventoryPanel));
}

// MuRet: the options panel is dialog 0x93 for the panels, which do not open while it is.
TEST(PanelRegistryTest, CanOpenWaitsForTheOptionsPanel)
{
    Tested tested;
    tested.dialogs.optionsPanel = true;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
}

TEST(PanelRegistryTest, CanOpenStopsAtTheFirstBlockingPanel)
{
    // The NPC shop is the first query: it does not reach the trade's.
    Tested tested;
    tested.state.npcShop = 1;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
    EXPECT_EQ(DrawsSince(tested.random), 1);
}

TEST(PanelRegistryTest, CanOpenKeepsItsPerIdRules)
{
    Tested tested;
    EXPECT_FALSE(tested.panels.CanOpen(PetPanel));
    tested.state.character = 1;
    EXPECT_TRUE(tested.panels.CanOpen(PetPanel));
    EXPECT_FALSE(tested.panels.CanOpen(PersonalShopPanel));
    tested.state.inventory = 1;
    EXPECT_TRUE(tested.panels.CanOpen(PersonalShopPanel));
    for (const std::int32_t map : {18, 23})
    {
        tested.world->CurrentMap() = Client::Maps::MapId{map};
        EXPECT_FALSE(tested.panels.CanOpen(FriendsPanel)) << map;
        EXPECT_FALSE(tested.panels.CanOpen(CommandsPanel)) << map;
        EXPECT_TRUE(tested.panels.CanOpen(PartyPanel)) << map;
    }
    tested.world->CurrentMap() = Client::Maps::MapId{17};
    EXPECT_TRUE(tested.panels.CanOpen(FriendsPanel));
    tested.world->CurrentMap() = Client::Maps::MapId{24};
    EXPECT_TRUE(tested.panels.CanOpen(CommandsPanel));
}

TEST(PanelRegistryTest, TheCastleSiegeListBlocksWithABusyCursor)
{
    Tested tested;
    tested.state.delegated.castleSiegeList = 1;
    EXPECT_TRUE(tested.panels.CanOpen(InventoryPanel));
    tested.runtime.npcGrids.chaosBox[31].id = 7;
    EXPECT_FALSE(tested.panels.CanOpen(InventoryPanel));
}

TEST(PanelRegistryTest, OpenTakesThePendingDialogUnlessItIsThePanelFriendlyOne)
{
    Tested tested;
    tested.dialogs.pending = 0x77;
    ASSERT_TRUE(tested.panels.Open(MovePanel).HasValue());
    EXPECT_EQ(tested.dialogs.current, 0x77);
    EXPECT_EQ(tested.dialogs.pending, 0);
    EXPECT_EQ(tested.state.overlayMode, MoveOverlayMode);

    Tested friendly;
    friendly.dialogs.current = PanelFriendlyDialog;
    friendly.dialogs.pending = 0x77;
    ASSERT_TRUE(friendly.panels.Open(MovePanel).HasValue());
    EXPECT_EQ(friendly.dialogs.current, PanelFriendlyDialog);
    EXPECT_EQ(friendly.dialogs.pending, 0x77);
}

TEST(PanelRegistryTest, TheMoveWindowOpensWithoutClosingTheOthers)
{
    Tested tested;
    tested.state.inventory = 1;
    const auto opened = tested.panels.Open(MovePanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(tested.state.inventory, 1);
    // Only CanOpen.
    EXPECT_EQ(DrawsSince(tested.random), 2);
}

TEST(PanelRegistryTest, ALogoutOrderKeepsThePanelsShut)
{
    Tested tested;
    tested.runtime.ui.logoutRequested = true;
    const auto opened = tested.panels.Open(InventoryPanel);
    ASSERT_TRUE(opened.HasValue());
    EXPECT_FALSE(opened.Value());
    EXPECT_EQ(tested.state.inventory, 0);
    EXPECT_TRUE(tested.sounds.empty());
}

TEST(PanelRegistryTest, TheInventoryKeepsTheCharacterOpen)
{
    Tested tested;
    tested.state.character = 1;
    tested.state.overlayMode = MoveOverlayMode;
    const auto opened = tested.panels.Open(InventoryPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(tested.state.character, 1);
    EXPECT_EQ(tested.state.overlayMode, 0);
}

// 0x65c020..0x65c946 (CL9 milestone 7): with a Dark Lord (+0x1d4 & 7 at 4), opening the inventory turns it on and
// then asks for the raven and the horse, the same A9 as the pet (its panel, with the inventory's id). Without the pet's
// panel it stops, with the inventory already on. The other classes ask for nothing.
TEST(PanelRegistryTest, TheDarkLordsInventoryAsksForBothPets)
{
    Tested tested;
    tested.world->Hero().characterClass = Client::Kernel::ClassNumberOf(Client::Kernel::CharacterClass::DarkLord);
    std::vector<std::uint8_t> inventoryWhenAsked;
    HookedPanel pets;
    pets.opened = [&tested, &inventoryWhenAsked](PanelId id) -> Client::Core::Expected<void, std::string>
    {
        EXPECT_EQ(id, InventoryPanel);
        inventoryWhenAsked.push_back(tested.state.inventory);
        return {};
    };
    tested.Register(PetPanel, pets);
    const auto opened = tested.panels.Open(InventoryPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(inventoryWhenAsked, (std::vector<std::uint8_t>{1}));

    Tested knight;
    knight.world->Hero().characterClass = Client::Kernel::ClassNumberOf(Client::Kernel::CharacterClass::DarkKnight);
    HookedPanel knightPets;
    knightPets.opened = [&inventoryWhenAsked](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        inventoryWhenAsked.push_back(0xff);
        return {};
    };
    knight.Register(PetPanel, knightPets);
    ASSERT_TRUE(knight.panels.Open(InventoryPanel).HasValue());
    EXPECT_EQ(inventoryWhenAsked, (std::vector<std::uint8_t>{1}));

    Tested unhooked;
    unhooked.world->Hero().characterClass = Client::Kernel::ClassNumberOf(Client::Kernel::CharacterClass::DarkLord);
    const auto cut = unhooked.panels.Open(InventoryPanel);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x65c039"), std::string::npos);
    EXPECT_EQ(unhooked.state.inventory, 1);
}

TEST(PanelRegistryTest, PanelsOfOtherWavesCutWhenTheyOpen)
{
    for (const PanelId id : {FriendsPanel, GuildPanel})
    {
        Tested tested;
        const auto opened = tested.panels.Open(id);
        ASSERT_FALSE(opened.HasValue()) << std::hex << id;
        EXPECT_NE(opened.Error().find("0x6599a0"), std::string::npos) << opened.Error();
    }
}

// 0x659c50..0x659c70 (CL9 milestone 2): the quests close everything but the character and open the list with
// 0x419840(−1), their panel's opening.
TEST(PanelRegistryTest, TheQuestsKeepTheCharacterOpenAndRunTheirHook)
{
    Tested tested;
    int hooks = 0;
    HookedPanel quests;
    quests.opened = [&hooks, &tested](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        ++hooks;
        tested.state.delegated.quest = 2;
        return {};
    };
    tested.Register(QuestPanel, quests);
    tested.state.character = 1;
    tested.state.party = 1;
    const auto opened = tested.panels.Open(QuestPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(hooks, 1);
    EXPECT_EQ(tested.state.character, 1);
    EXPECT_EQ(tested.state.party, 0);
    EXPECT_TRUE(tested.panels.IsOpen(QuestPanel));
}

TEST(PanelRegistryTest, OpeningTheQuestsWithoutTheirObjectCuts)
{
    Tested tested;
    const auto opened = tested.panels.Open(QuestPanel);
    ASSERT_FALSE(opened.HasValue());
    EXPECT_NE(opened.Error().find("0x419840"), std::string::npos) << opened.Error();
}

// 0x657b19..0x657b31: closing the quests is 0x419900, which sets the window to 0 and sends the C1 03 31.
TEST(PanelRegistryTest, ClosingTheQuestsSendsTheWindowClose)
{
    Tested tested;
    int sent = 0;
    HookedPanel quests;
    quests.closing = [&sent, &tested](PanelId /*id*/, bool /*aux*/) -> Client::Core::Expected<bool, std::string>
    {
        EXPECT_EQ(tested.state.delegated.quest, 0) << "0x419900 pone la ventana en 0 antes del C1 03 31";
        ++sent;
        return true;
    };
    tested.Register(QuestPanel, quests);
    tested.state.delegated.quest = 1;
    const auto closed = tested.panels.CloseByMask(QuestPanel);
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    EXPECT_EQ(tested.state.delegated.quest, 0);
    EXPECT_EQ(sent, 1);
    // Closed, the query gives false and sends no other.
    ASSERT_TRUE(tested.panels.CloseByMask(QuestPanel).HasValue());
    EXPECT_EQ(sent, 1);
}

TEST(PanelRegistryTest, ClosingTheQuestsWithoutTheCableCuts)
{
    Tested tested;
    tested.state.delegated.quest = 2;
    const auto closed = tested.panels.CloseByMask(QuestPanel);
    ASSERT_FALSE(closed.HasValue());
    EXPECT_NE(closed.Error().find("0x419900"), std::string::npos) << closed.Error();
    EXPECT_EQ(tested.state.delegated.quest, 2);
}

TEST(PanelRegistryTest, TheCharacterKeepsTheInventoryOpenAndRunsItsHook)
{
    Tested tested;
    int hooks = 0;
    HookedPanel character;
    character.opened = [&hooks](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        ++hooks;
        return {};
    };
    tested.Register(CharacterPanel, character);
    tested.state.inventory = 1;
    tested.state.overlayMode = MoveOverlayMode;
    const auto opened = tested.panels.Open(CharacterPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(tested.state.character, 1);
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(tested.state.overlayMode, 0);
    EXPECT_EQ(hooks, 1);
    // CanOpen: 0x10000 and 0x20; 0x657ab0's mask (without 0x4000000): 0x20 and 0x10000.
    EXPECT_EQ(DrawsSince(tested.random), 4);
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
}

// 0x659f3d: the friends close nothing and run 0x491080 (CL9 milestone 9), which draws its own rand(); here, the 2 of
// CanOpen.
TEST(PanelRegistryTest, TheFriendsRunTheirHookWithoutClosingAnything)
{
    Tested tested;
    int hooks = 0;
    HookedPanel friends;
    friends.opened = [&hooks](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        ++hooks;
        return {};
    };
    tested.Register(FriendsPanel, friends);
    tested.state.inventory = 1;
    const auto opened = tested.panels.Open(FriendsPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_EQ(hooks, 1);
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(DrawsSince(tested.random), 2);
}

TEST(PanelRegistryTest, TheCharacterWithoutItsHookIsACut)
{
    Tested tested;
    const auto opened = tested.panels.Open(CharacterPanel);
    ASSERT_FALSE(opened.HasValue());
    EXPECT_NE(opened.Error().find("0x65c966"), std::string::npos) << opened.Error();
    // 0x65c95f already opened it.
    EXPECT_EQ(tested.state.character, 1);
}

TEST(PanelRegistryTest, AnErrorOfTheCharacterHookStopsBeforeTheSounds)
{
    Tested tested;
    HookedPanel character;
    character.opened = [](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    { return Client::Core::Unexpected(std::string("gancho")); };
    tested.Register(CharacterPanel, character);
    const auto opened = tested.panels.Open(CharacterPanel);
    ASSERT_FALSE(opened.HasValue());
    EXPECT_EQ(opened.Error(), "gancho");
    EXPECT_TRUE(tested.sounds.empty());
}

// 0x659fd9..0x65a8af (CL9 milestone 4): the pet, with the character open, closes the rest but the character and the
// friends, sets 0x723911 to 2 (0x420cb0) and asks for the raven and the horse (the hook); closing it, or the
// character, sets it back to 0 (0x420ca0). Without the hook, opening it stops after 0x420cb0.
TEST(PanelRegistryTest, ThePetOpensBesideTheCharacterAndAsksForBothPets)
{
    Tested tested;
    tested.state.character = 1;
    tested.state.overlayMode = MoveOverlayMode;
    std::vector<std::uint8_t> petWhenAsked;
    HookedPanel pets;
    pets.opened = [&tested, &petWhenAsked](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        petWhenAsked.push_back(tested.state.delegated.pet);
        return {};
    };
    tested.Register(PetPanel, pets);
    const auto opened = tested.panels.Open(PetPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(petWhenAsked, (std::vector<std::uint8_t>{2}));
    EXPECT_TRUE(tested.panels.IsOpen(PetPanel));
    EXPECT_EQ(tested.state.character, 1);
    EXPECT_EQ(tested.state.overlayMode, 0);

    const auto closed = tested.panels.Close(PetPanel);
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    EXPECT_EQ(tested.state.delegated.pet, 0);
    EXPECT_EQ(tested.state.character, 1);

    ASSERT_TRUE(tested.panels.Open(PetPanel).HasValue());
    ASSERT_TRUE(tested.panels.Close(CharacterPanel).HasValue());
    EXPECT_EQ(tested.state.delegated.pet, 0);
    EXPECT_EQ(tested.state.character, 0);

    Tested unhooked;
    unhooked.state.character = 1;
    const auto cut = unhooked.panels.Open(PetPanel);
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x659ff6"), std::string::npos) << cut.Error();
    EXPECT_EQ(unhooked.state.delegated.pet, 2);
}

// 0x659a82..0x659c44: the party closes the rest but the friends, sets the count to 0 and asks for the list (the hook)
// before turning on, and sounds. The only rand() are the trade and shop queries, in CanOpen and in what it closes.
// 0x65b240..0x65b260: close the mask before turning the panel on and clear its acceptance; no inventory opens.
TEST(PanelRegistryTest, OpeningPanel2000ClosesItsMaskAndResetsAcceptance)
{
    for (const std::int32_t map : {0, 2, 3})
    {
        Tested tested;
        tested.world->CurrentMap() = Client::Maps::MapId{map};
        tested.state.inventory = 1;
        tested.state.party = 1;
        tested.state.field78abb08 = 1;
        const auto opened = tested.panels.Open(Panel2000);
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
        EXPECT_TRUE(opened.Value());
        EXPECT_EQ(tested.state.panel2000, 1);
        EXPECT_EQ(tested.state.field78abb08, 0);
        EXPECT_EQ(tested.state.inventory, 0);
        EXPECT_EQ(tested.state.party, 0);
        EXPECT_EQ(DrawsSince(tested.random), 4);
        EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
        EXPECT_EQ(tested.panels.WorldWidth(), OnePanelWorldWidth);
    }
}

// 0x658be3..0x658bea: two bytes, with no packet or sound from CloseByMask; Close adds its common sounds.
TEST(PanelRegistryTest, ClosingPanel2000ClearsBothBytes)
{
    Tested tested;
    tested.state.panel2000 = 1;
    tested.state.field78abb08 = 1;
    ASSERT_TRUE(tested.panels.CloseByMask(Panel2000).HasValue());
    EXPECT_EQ(tested.state.panel2000, 0);
    EXPECT_EQ(tested.state.field78abb08, 0);
    EXPECT_TRUE(tested.sounds.empty());
    EXPECT_EQ(DrawsSince(tested.random), 0);
}

TEST(PanelRegistryTest, OpeningThePartyAsksForTheListBeforeItsByte)
{
    Tested tested;
    tested.state.overlayMode = MoveOverlayMode;
    std::vector<std::uint8_t> partyWhenAsked;
    HookedPanel party;
    party.opened = [&tested, &partyWhenAsked](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        partyWhenAsked.push_back(tested.state.party);
        return {};
    };
    tested.Register(PartyPanel, party);
    const auto opened = tested.panels.Open(PartyPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(partyWhenAsked, (std::vector<std::uint8_t>{0}));
    EXPECT_EQ(tested.state.party, 1);
    EXPECT_EQ(tested.state.overlayMode, 0) << "la ventana /move se cierra";
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
    EXPECT_TRUE(tested.panels.IsOpen(PartyPanel));
    EXPECT_EQ(tested.panels.WorldWidth(), OnePanelWorldWidth);

    // Already open, Open does nothing: it neither asks for the list nor sounds.
    tested.sounds.clear();
    const auto again = tested.panels.Open(PartyPanel);
    ASSERT_TRUE(again.HasValue());
    EXPECT_FALSE(again.Value());
    EXPECT_EQ(partyWhenAsked.size(), 1u);
    EXPECT_TRUE(tested.sounds.empty());

    // Close(4) goes through CloseByMask and sounds.
    const auto closed = tested.panels.Close(PartyPanel);
    ASSERT_TRUE(closed.HasValue());
    EXPECT_TRUE(closed.Value());
    EXPECT_EQ(tested.state.party, 0);
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
    EXPECT_EQ(DrawsSince(tested.random), 4) << "las consultas del comercio y de la tienda de CanOpen y de CloseByMask";
}

// Without the cable (the hook), opening the party stops where the original builds the C1 03 42, without turning it on.
TEST(PanelRegistryTest, OpeningThePartyWithoutTheListRequestCuts)
{
    Tested tested;
    const auto opened = tested.panels.Open(PartyPanel);
    ASSERT_FALSE(opened.HasValue());
    EXPECT_NE(opened.Error().find("0x659aa0"), std::string::npos) << opened.Error();
    EXPECT_EQ(tested.state.party, 0);
    EXPECT_TRUE(tested.sounds.empty());
}

// 0x659c7a..0x659e41: the guild asks for the list (the hook) before its byte; 0x65be98: window 2 only turns on its own.
// Both draw the four rand() of CanOpen and CloseByMask; closing them goes through their hooks (0x6522f0 and 0x6570b0).
TEST(PanelRegistryTest, TheGuildWindowsOpenWithTheirHooksAndCloseThroughThem)
{
    Tested tested;
    std::vector<std::uint8_t> guildWhenAsked;
    HookedPanel guild;
    guild.opened = [&tested, &guildWhenAsked](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        guildWhenAsked.push_back(tested.state.delegated.guild);
        return {};
    };
    int closings = 0;
    guild.closing = [&tested, &closings](PanelId /*id*/, bool /*aux*/) -> Client::Core::Expected<bool, std::string>
    {
        ++closings;
        tested.state.delegated.guild = 0;
        return true;
    };
    tested.Register(GuildPanel, guild);
    const auto opened = tested.panels.Open(GuildPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(guildWhenAsked, (std::vector<std::uint8_t>{0}));
    EXPECT_EQ(tested.state.delegated.guild, 1);
    EXPECT_EQ(DrawsSince(tested.random), 4);

    // Opening window 2 closes the guild through its hook.
    const auto second = tested.panels.Open(SecondGuildPanel);
    ASSERT_TRUE(second.HasValue()) << second.Error();
    EXPECT_TRUE(second.Value());
    EXPECT_EQ(closings, 1);
    EXPECT_EQ(tested.state.delegated.secondGuild, 1);
    EXPECT_EQ(DrawsSince(tested.random), 8);

    // Without window 2's panel, closing it stops.
    EXPECT_FALSE(tested.panels.Close(SecondGuildPanel).HasValue());
}

// 0x65a91c..0x65a934: the commands turn on +4 of [0x6e592c]; in Chaos Castle CanOpen does not allow them.
TEST(PanelRegistryTest, OpeningTheCommandsSetsTheirByte)
{
    Tested tested;
    tested.state.party = 1;
    const auto opened = tested.panels.Open(CommandsPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(tested.state.delegated.commands, 1);
    EXPECT_EQ(tested.state.party, 0) << "cierra lo demás";
    EXPECT_TRUE(tested.panels.IsOpen(CommandsPanel));
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));

    Tested chaosCastle;
    chaosCastle.world->CurrentMap() = Client::Maps::MapId{20};
    const auto refused = chaosCastle.panels.Open(CommandsPanel);
    ASSERT_TRUE(refused.HasValue());
    EXPECT_FALSE(refused.Value());
    EXPECT_EQ(chaosCastle.state.delegated.commands, 0);
}

// 0x65897a..0x658999: closing the commands (by Close, Esc or CloseAll) leaves the object as entering the game leaves
// it.
TEST(PanelRegistryTest, ClosingTheCommandsResetsTheirObject)
{
    const auto arrange = [](Tested& tested)
    {
        DelegatedPanels& delegated = tested.state.delegated;
        delegated.commands = 1;
        delegated.commandsWindow.target = 7;
        delegated.commandsWindow.chosen = 4;
        delegated.commandsWindow.states[4] = 0;
        delegated.commandsWindow.states[11] = 0xfe;
    };
    const auto expectReset = [](const Tested& tested)
    {
        const DelegatedPanels& delegated = tested.state.delegated;
        EXPECT_EQ(delegated.commands, 0);
        EXPECT_EQ(delegated.commandsWindow.target, -1);
        EXPECT_EQ(delegated.commandsWindow.chosen, -1);
        for (const std::uint8_t state : delegated.commandsWindow.states)
            EXPECT_EQ(state, CommandReady);
    };
    Tested closed;
    arrange(closed);
    ASSERT_TRUE(closed.panels.Close(CommandsPanel).HasValue());
    expectReset(closed);
    EXPECT_EQ(closed.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));

    Tested escaped;
    arrange(escaped);
    const auto key = escaped.panels.PanelKey(0x1b);
    ASSERT_TRUE(key.HasValue());
    EXPECT_TRUE(key.Value());
    expectReset(escaped);

    Tested all;
    arrange(all);
    ASSERT_TRUE(all.panels.CloseAll().HasValue());
    expectReset(all);
}

TEST(PanelRegistryTest, CloseByMaskQueriesOnlyWhatIsInTheMask)
{
    Tested all;
    const auto closedAll = all.panels.CloseByMask(AllPanels);
    ASSERT_TRUE(closedAll.HasValue());
    EXPECT_TRUE(closedAll.Value());
    EXPECT_EQ(DrawsSince(all.random), 2);

    Tested trade;
    ASSERT_TRUE(trade.panels.CloseByMask(TradePanel).HasValue());
    EXPECT_EQ(DrawsSince(trade.random), 1);

    Tested none;
    ASSERT_TRUE(none.panels.CloseByMask(~(TradePanel | NpcShopPanel)).HasValue());
    EXPECT_EQ(DrawsSince(none.random), 0);
}

TEST(PanelRegistryTest, CloseByMaskClosesTheOwnPanels)
{
    Tested tested;
    tested.state.character = 1;
    tested.state.party = 1;
    tested.state.overlayMode = MoveOverlayMode;
    tested.state.inventory = 1;
    tested.state.field78abb00 = 2;
    const auto closed = tested.panels.CloseByMask(AllPanels);
    ASSERT_TRUE(closed.HasValue()) << closed.Error();
    EXPECT_EQ(tested.state.character, 0);
    EXPECT_EQ(tested.state.party, 0);
    EXPECT_EQ(tested.state.overlayMode, 0);
    EXPECT_EQ(tested.state.inventory, 0);
    EXPECT_EQ(tested.state.field78abb00, 0);
    EXPECT_TRUE(tested.sounds.empty());
}

// 0x658a04..0x658bc7 and 0x658bfa..0x658dbe: closing an event NPC sends the C1 03 31 (the hook) and sets 0x7d53712 to
// 0; 0x65cae0(0x1000) then closes the inventory. Without the hook, it stops with its address.
TEST(PanelRegistryTest, ClosingAnEventNpcSendsTheWindowClose)
{
    for (const std::uint8_t kind : {std::uint8_t{0}, std::uint8_t{1}})
    {
        SCOPED_TRACE(kind);
        Tested tested;
        int sent = 0;
        HookedPanel eventNpcs;
        eventNpcs.closing = [&sent, &tested](PanelId /*id*/, bool /*aux*/) -> Client::Core::Expected<bool, std::string>
        {
            EXPECT_EQ(tested.state.eventNpc, 1) << "el C1 03 31 sale antes de cerrarlo";
            ++sent;
            return true;
        };
        tested.Register(EventNpcPanel | SecondEventNpcPanel, eventNpcs);
        tested.state.eventNpc = 1;
        tested.state.eventNpcKind = kind;
        tested.state.inventory = 1;
        const PanelId id = kind == 0 ? EventNpcPanel : SecondEventNpcPanel;
        const auto closed = tested.panels.Close(id);
        ASSERT_TRUE(closed.HasValue()) << closed.Error();
        EXPECT_TRUE(closed.Value());
        EXPECT_EQ(sent, 1);
        EXPECT_EQ(tested.state.eventNpc, 0);
        EXPECT_EQ(tested.state.eventNpcKind, kind);
        EXPECT_EQ(tested.state.inventory, kind == 0 ? 0 : 1);
        EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c}));
    }
    Tested tested;
    tested.state.eventNpc = 1;
    const auto closed = tested.panels.Close(EventNpcPanel);
    ASSERT_FALSE(closed.HasValue());
    EXPECT_NE(closed.Error().find("0x657ab0(0x1000)"), std::string::npos) << closed.Error();
    EXPECT_EQ(tested.state.eventNpc, 1);
}

TEST(PanelRegistryTest, CloseByMaskFollowsTheFixedOrder)
{
    // The character is first: with the trade open and without its grids, it stops at the trade after closing it.
    Tested tested;
    tested.state.character = 1;
    tested.state.trade = 1;
    tested.state.inventory = 1;
    const auto closed = tested.panels.CloseByMask(AllPanels);
    ASSERT_FALSE(closed.HasValue());
    EXPECT_NE(closed.Error().find("0x657fb5"), std::string::npos) << closed.Error();
    EXPECT_EQ(tested.state.character, 0);
    EXPECT_EQ(tested.state.inventory, 1);
}

// 0x659e46..0x659f38: opening the trade closes the rest, opens the inventory (with its sounds) and writes the
// protected byte: its IsOpen, the 0x10000 and the 0x20 of CanOpen, the 0x10000 of the close, the inventory's four and
// the write (9).
TEST(PanelRegistryTest, OpeningTheTradeOpensTheInventoryAndWritesTheProtectedByte)
{
    Tested tested;
    const auto opened = tested.panels.Open(TradePanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_TRUE(opened.Value());
    EXPECT_EQ(tested.state.trade, 1);
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(tested.state.tradeDepth, 0);
    EXPECT_EQ(DrawsSince(tested.random), 9);
    EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c, 0x19, 0x1c}));
}

// 0x65cb5b with the trade: its IsOpen, the close's, the hook (the grids and, with aux at 0, the 3D) and the write of
// the byte at 0; then the inventory, with the same aux.
TEST(PanelRegistryTest, ClosingTheTradeRunsItsHookBetweenTheQueryAndTheWrite)
{
    for (const bool aux : {false, true})
    {
        Tested tested;
        std::vector<bool> hooked;
        HookedPanel trade;
        trade.closing = [&tested, &hooked](PanelId /*id*/, bool closedAux) -> Client::Core::Expected<bool, std::string>
        {
            hooked.push_back(closedAux);
            EXPECT_EQ(DrawsSince(tested.random), 2);
            if (!closedAux)
                tested.random.Discard(2);
            return true;
        };
        tested.Register(TradePanel, trade);
        tested.state.trade = 1;
        tested.state.inventory = 1;
        const auto closed = tested.panels.Close(TradePanel, aux);
        ASSERT_TRUE(closed.HasValue()) << closed.Error();
        EXPECT_EQ(hooked, (std::vector<bool>{aux}));
        EXPECT_EQ(tested.state.trade, 0);
        EXPECT_EQ(tested.state.inventory, 0);
        EXPECT_EQ(DrawsSince(tested.random), aux ? 3 : 5);
    }
}

TEST(PanelRegistryTest, EscapeWithNothingOpenDrawsTwoAndClosesNothing)
{
    Tested tested;
    const auto key = tested.panels.PanelKey(0x1b);
    ASSERT_TRUE(key.HasValue());
    EXPECT_FALSE(key.Value());
    EXPECT_EQ(DrawsSince(tested.random), 2);
}

TEST(PanelRegistryTest, EscapeClosesTheLowestOpenBit)
{
    Tested tested;
    tested.state.overlayMode = MoveOverlayMode;
    tested.state.inventory = 1;
    const auto key = tested.panels.PanelKey(0x1b);
    ASSERT_TRUE(key.HasValue()) << key.Error();
    EXPECT_TRUE(key.Value());
    EXPECT_EQ(tested.state.overlayMode, 0);
    EXPECT_EQ(tested.state.inventory, 1);
    // It stays at 2: it does not reach the trade.
    EXPECT_EQ(DrawsSince(tested.random), 0);
    EXPECT_EQ(tested.sounds.size(), 2u);
}

TEST(PanelRegistryTest, EscapeWithOnlyTheInventoryDrawsFour)
{
    Tested tested;
    tested.state.inventory = 1;
    const auto key = tested.panels.PanelKey(0x1b);
    ASSERT_TRUE(key.HasValue()) << key.Error();
    EXPECT_TRUE(key.Value());
    EXPECT_EQ(tested.state.inventory, 0);
    EXPECT_EQ(DrawsSince(tested.random), 4);
}

TEST(PanelRegistryTest, OtherKeysGoOnlyToThePanelDialog)
{
    Tested tested;
    tested.state.inventory = 1;
    const auto key = tested.panels.PanelKey(0x0d);
    ASSERT_TRUE(key.HasValue());
    EXPECT_FALSE(key.Value());
    EXPECT_EQ(tested.state.inventory, 1);

    // 0x657880: with the panels' dialog open (without its opener), Esc closes it itself and the window stays.
    tested.state.delegated.panelDialog.opened = 1;
    const auto escape = tested.panels.PanelKey(0x1b);
    ASSERT_TRUE(escape.HasValue()) << escape.Error();
    EXPECT_TRUE(escape.Value());
    EXPECT_EQ(tested.state.delegated.panelDialog.opened, 0);
    EXPECT_EQ(tested.state.inventory, 1);
}

TEST(PanelRegistryTest, CloseAllWithNothingOpenDrawsTwo)
{
    Tested tested;
    ASSERT_TRUE(tested.panels.CloseAll().HasValue());
    EXPECT_EQ(DrawsSince(tested.random), 2);
}

TEST(PanelRegistryTest, TheObjectPanelsStepDoesNotDraw)
{
    Tested tested;
    ASSERT_TRUE(tested.panels.StepTheObjectPanels().HasValue());
    EXPECT_EQ(DrawsSince(tested.random), 0);
    tested.state.delegated.guild = 1;
    EXPECT_FALSE(tested.panels.StepTheObjectPanels().HasValue());
}

// 0x657930: with [0x7d536f4] open, its step (0x657959) before looking at the guild; without the guild's panel, it
// stops. The steps read the UI step's frame.
TEST(PanelRegistryTest, TheObjectPanelsStepTheSecondGuildWindowFirst)
{
    Tested tested;
    const Client::Input::InputState input;
    const GameUiContext frame{.world = *tested.world, .random = tested.random, .input = input};
    PanelRegistry stepped(frame);
    tested.state.delegated.secondGuild = 1;
    EXPECT_FALSE(stepped.StepTheObjectPanels().HasValue());
    int steps = 0;
    HookedPanel secondGuild;
    secondGuild.step = [&steps](PanelId /*id*/) -> Client::Core::Expected<void, std::string>
    {
        ++steps;
        return {};
    };
    tested.Register(SecondGuildPanel, secondGuild);
    ASSERT_TRUE(stepped.StepTheObjectPanels().HasValue());
    EXPECT_EQ(steps, 1);
    tested.state.delegated.guild = 1;
    const auto cut = stepped.StepTheObjectPanels();
    ASSERT_FALSE(cut.HasValue());
    EXPECT_NE(cut.Error().find("0x657930(0x10)"), std::string::npos) << cut.Error();
    EXPECT_EQ(steps, 2);
    // 0x657959 and then 0x657977: window 2 and the guild's.
    std::string order;
    HookedPanel guilds;
    guilds.step = [&order](PanelId id) -> Client::Core::Expected<void, std::string>
    {
        order += id == SecondGuildPanel ? "2" : "1";
        return {};
    };
    tested.world->PanelTable().Unregister(secondGuild);
    tested.Register(GuildPanel | SecondGuildPanel, guilds);
    ASSERT_TRUE(stepped.StepTheObjectPanels().HasValue());
    EXPECT_EQ(order, "21");
}

TEST(PanelRegistryTest, TheWorldIsFullWidthWithNothingOpenAndDrawsNothing)
{
    Tested tested;
    EXPECT_EQ(tested.panels.WorldWidth(), FullWorldWidth);
    EXPECT_EQ(DrawsSince(tested.random), 0);
}

TEST(PanelRegistryTest, TheInventoryTakesOnePanelAndDrawsTwo)
{
    Tested tested;
    tested.state.inventory = 1;
    EXPECT_EQ(tested.panels.WorldWidth(), OnePanelWorldWidth);
    EXPECT_EQ(DrawsSince(tested.random), 2);
}

TEST(PanelRegistryTest, TheInventoryWithTheCharacterTakesTwoPanels)
{
    Tested tested;
    tested.state.inventory = 1;
    tested.state.character = 1;
    EXPECT_EQ(tested.panels.WorldWidth(), TwoPanelWorldWidth);
    EXPECT_EQ(DrawsSince(tested.random), 0);
}

TEST(PanelRegistryTest, ThePairsThatTakeTwoPanels)
{
    Tested quest;
    quest.state.character = 1;
    quest.state.delegated.quest = 2;
    EXPECT_EQ(quest.panels.WorldWidth(), TwoPanelWorldWidth);

    Tested trainer;
    trainer.state.inventory = 1;
    trainer.state.delegated.trainer = 1;
    EXPECT_EQ(trainer.panels.WorldWidth(), TwoPanelWorldWidth);

    Tested list;
    list.state.inventory = 1;
    list.state.delegated.castleSiegeList = 1;
    list.state.delegated.castleSiegeListMode = 3;
    EXPECT_EQ(list.panels.WorldWidth(), OnePanelWorldWidth);
    list.world->Hero().word1f2 = 0;
    list.world->Hero().guildStatus = 0x80;
    EXPECT_EQ(list.panels.WorldWidth(), TwoPanelWorldWidth);
}

TEST(PanelRegistryTest, OnePanelOnTheRight)
{
    for (const PanelId id : {CharacterPanel, PartyPanel, MovePanel})
    {
        Tested tested;
        tested.state.character = id == CharacterPanel ? 1 : 0;
        tested.state.party = id == PartyPanel ? 1 : 0;
        tested.state.overlayMode = id == MovePanel ? MoveOverlayMode : 0;
        const std::int32_t expected = id == MovePanel ? FullWorldWidth : OnePanelWorldWidth;
        EXPECT_EQ(tested.panels.WorldWidth(), expected) << std::hex << id;
    }
    Tested chips;
    chips.state.field78abb00 = 1;
    EXPECT_EQ(chips.panels.WorldWidth(), OnePanelWorldWidth);
}

TEST(PanelRegistryTest, TheSiegeWeaponAndTheGateTakeOnePanel)
{
    Tested weapon;
    weapon.state.inventory = 1;
    weapon.state.character = 1;
    weapon.state.delegated.siegeWeapon = 1;
    EXPECT_EQ(weapon.panels.WorldWidth(), OnePanelWorldWidth);

    Tested gate;
    gate.state.delegated.siegeGate = 1;
    EXPECT_EQ(gate.panels.WorldWidth(), OnePanelWorldWidth);
}
// 0x65b265 and 0x65b29b: close the other panels and open the inventory before the event byte, keeping the window's
// kind. Each Open emits its pair of sounds.
TEST(PanelRegistryTest, BothEventNpcsOpenTheInventoryBeforePublishingTheirKind)
{
    for (const PanelId id : {EventNpcPanel, SecondEventNpcPanel})
    {
        Tested tested;
        const auto opened = tested.panels.Open(id);
        ASSERT_TRUE(opened.HasValue()) << opened.Error();
        EXPECT_TRUE(opened.Value());
        EXPECT_EQ(tested.state.inventory, 1);
        EXPECT_EQ(tested.state.eventNpc, 1);
        EXPECT_EQ(tested.state.eventNpcKind, id == EventNpcPanel ? 0 : 1);
        EXPECT_TRUE(tested.panels.IsOpen(id));
        EXPECT_EQ(tested.sounds, (std::vector<std::int32_t>{0x19, 0x1c, 0x19, 0x1c}));
        EXPECT_EQ(DrawsSince(tested.random), 8);
    }
}

TEST(PanelRegistryTest, SwitchingTheEventNpcClosesTheOldKindBeforeOpeningTheInventory)
{
    Tested tested;
    tested.state.eventNpc = 1;
    tested.state.eventNpcKind = 0;
    tested.state.inventory = 1;
    int sent = 0;
    HookedPanel eventNpcs;
    eventNpcs.closing = [&](PanelId /*id*/, bool /*aux*/) -> Client::Core::Expected<bool, std::string>
    {
        EXPECT_EQ(tested.state.eventNpcKind, 0);
        EXPECT_EQ(tested.state.inventory, 1);
        ++sent;
        return true;
    };
    tested.Register(EventNpcPanel | SecondEventNpcPanel, eventNpcs);
    const auto opened = tested.panels.Open(SecondEventNpcPanel);
    ASSERT_TRUE(opened.HasValue()) << opened.Error();
    EXPECT_EQ(sent, 1);
    EXPECT_EQ(tested.state.eventNpcKind, 1);
    EXPECT_EQ(tested.state.inventory, 1);
    EXPECT_EQ(tested.state.eventNpc, 1);
    EXPECT_EQ(DrawsSince(tested.random), 8);
}

} // namespace
