#include "Session/OpcodeTable.h"

#include "Network/Packet.h"
#include "Protocol/Actors/Viewport.h"
#include "Protocol/CastleSiege/CastleBattle.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Chat/Messages.h"
#include "Protocol/Combat/Combat.h"
#include "Protocol/Events/Events.h"
#include "Protocol/Movement/Movement.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Guild/Guild.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Messenger/Friends.h"
#include "Protocol/Messenger/Letters.h"
#include "Protocol/Movement/World.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Protocol/Opcodes.h"
#include "Protocol/Party/Party.h"
#include "Protocol/PersonalShop/PersonalShop.h"
#include "Protocol/Pets/PetInfo.h"
#include "Protocol/Pets/PetOrders.h"
#include "Protocol/Player/LevelUpPoint.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Player/PkLevel.h"
#include "Protocol/Player/PoisonDamage.h"
#include "Protocol/Player/SpecialTime.h"
#include "Protocol/Quests/Quest.h"
#include "Protocol/Session/Keepalive.h"
#include "Protocol/Skills/Skill.h"
#include "Protocol/Social/Duel.h"
#include "Protocol/Social/Trade.h"
#include "Protocol/Weather/Weather.h"
#include "Actors/In/ActionReply.h"
#include "CastleSiege/In/CastleBattleReceive.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "Chat/In/ChatReceive.h"
#include "Combat/In/CombatReplies.h"
#include "Items/In/FloorItemPackets.h"
#include "Messenger/In/FriendReplies.h"
#include "Messenger/In/LetterReplies.h"
#include "Guild/In/GuildReceive.h"
#include "Items/In/ItemReplies.h"
#include "Player/In/LevelUpPointReply.h"
#include "Player/In/PoisonDamageReply.h"
#include "Player/In/SpecialTimeReply.h"
#include "Combat/In/MagicAttackCount.h"
#include "Monsters/In/MonsterViewport.h"
#include "Actors/In/MovementReplies.h"
#include "Npc/In/NpcReplies.h"
#include "PersonalShop/In/ShopReplies.h"
#include "Pets/In/PetOrders.h"
#include "Pets/In/PetInfoReply.h"
#include "Actors/In/PkLevelReply.h"
#include "Quests/In/QuestReplies.h"
#include "Skills/In/SkillReplies.h"
#include "Social/In/SocialReplies.h"
#include "Actors/In/EquipmentShown.h"
#include "Actors/In/Transformed.h"
#include "Actors/In/ViewportLeave.h"
#include "Actors/In/ViewportPlayers.h"
#include "Actors/In/ViewportPosition.h"
#include "FrontEnd/In/CharacterReplies.h"
#include "FrontEnd/In/LoginReplies.h"
#include "Session/Route.h"
#include "Session/In/SessionHandlers.h"
#include "Weather/In/WeatherReply.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <variant>

namespace Client::Session
{
namespace
{
// 0x4e2b10 with the events' opcodes: none looks at the scene, the session's state or the encryption flag. The 0B's
// copy to the ring of 0x77f27b4 (0x4e3594..0x4e361c) is its row's.
template <Ignored What>
constexpr auto RoutedEvent = &Route<What, &Protocol::Events::ReadEventPacket, &In::ReceiveEventPacket>;

constexpr auto RoutedCrywolf =
    &Route<"se ignora el paquete de evento BD", &Protocol::Events::ReadCrywolfPacket, &In::ReceiveCrywolfPacket>;

constexpr auto RoutedGuild =
    &Route<"se ignora el paquete del gremio", &Protocol::Guild::ReadGuildPacket, &Guild::In::ApplyGuildPacket>;

constexpr auto RoutedCastle = &Route<"se ignora el paquete del castillo", &Protocol::CastleSiege::ReadCastleSiegePacket,
                                     &CastleSiege::In::ApplyCastleSiegePacket>;

constexpr auto RoutedBattle =
    &Route<"se ignora el paquete de la batalla del castillo", &Protocol::CastleSiege::ReadCastleBattlePacket,
           &CastleSiege::In::ApplyCastleBattlePacket>;
} // namespace

std::span<const OpcodeRow> GameServerOpcodes()
{
    using namespace Protocol;
    static constexpr std::array<OpcodeRow, 219> Rows{
        // 04 § El chat que llega: no case looks at the session's state or the encryption flag. The 00 and the 0D look
        // at the scene (Chat::In::ApplyChat, Chat::In::ApplyNotice).
        Row(ChatOpcode, std::nullopt, 0x4e33e4, "Chat",
            &Route<"se ignora el chat (00)", &Protocol::Chat::ReadChat, &Client::Chat::In::ApplyChat>),
        Row(KeyChatOpcode, std::nullopt, 0x4e33fc, "KeyChat",
            &Route<"se ignora el chat por clave (01)", &Protocol::Chat::ReadKeyChat, &Client::Chat::In::ApplyKeyChat>),
        Row(WhisperOpcode, std::nullopt, 0x4e34ea, "Whisper",
            &Route<"se ignora el susurro (02)", &Protocol::Chat::ReadWhisper, &Client::Chat::In::ApplyWhisper>),
        Row(MainCheckOpcode, std::nullopt, 0x4e357c, "MainCheck", &Flow<&Client::FrontEnd::In::OnMainCheck>),
        Row(ActorStateOpcode, std::nullopt, 0x4e3a5c, "ActorState",
            &Route<"se ignora el estado del personaje (07)", &Protocol::Skills::ReadActorState,
                   &Client::Skills::In::ApplyActorState>),
        Row(EventStateOpcode, std::nullopt, 0x4e3594, "EventState", RoutedEvent<"se ignora el paquete de evento 0B">,
            CopiedToRing),
        Row(WhisperResultOpcode, std::nullopt, 0x4e366f, "WhisperResult",
            &Route<"se ignora el resultado del susurro (0C)", &Protocol::Chat::ReadWhisperResult,
                   &Client::Chat::In::ApplyWhisperResult>),
        Row(NoticeOpcode, std::nullopt, 0x4e369d, "Notice",
            &Route<"se ignora el aviso (0D)", &Protocol::Chat::ReadNotice, &Client::Chat::In::ApplyNotice>),
        Row(KeepaliveOpcode, std::nullopt, 0, "Keepalive", SentOnly{}),
        // 0x4e36b5: no scene guard, login state or encryption check; the Connection already normalized the C3.
        Row(WeatherOpcode, std::nullopt, 0x4e36b5, "Weather",
            &Route<"se ignora el clima (0F)", &Protocol::Weather::ReadWeather, &Client::Weather::In::ApplyWeather>),
        Row(SkillHitsOpcode, std::nullopt, 0, "SkillHits", SentOnly{}),
        // 0x4e372e, 0x4e3819, 0x4e3b2c, 0x4e36c5, 0x4e3716, 0x4e37d1, 0x4e37e9 and 0x4e4643: the viewport's cases look
        // at neither the scene nor the encryption flag.
        Row(ViewportPlayersOpcode, std::nullopt, 0x4e372e, "ViewportPlayers",
            &Route<"se ignoran los jugadores del viewport (12)", &Protocol::Actors::ReadPlayers,
                   &Client::Actors::In::ApplyViewportPlayers, AnyEncryption,
                   OrItsShortForm<&Protocol::Actors::ReadShortPlayers, &Client::Actors::In::ApplyViewportPlayers>>,
            CopiedToRing),
        Row(ViewportMonstersOpcode, std::nullopt, 0x4e37d1, "ViewportMonsters",
            &Route<"se ignoran los monstruos del viewport (13)", &Protocol::Actors::ReadMonsters,
                   &Monsters::In::ApplyViewportMonsters>),
        Row(ViewportLeaveOpcode, std::nullopt, 0x4e3819, "ViewportLeave",
            &Route<"se ignoran las bajas del viewport (14)", &Protocol::Actors::ReadLeave,
                   &Client::Actors::In::ApplyViewportLeave>),
        // The 0.97 GameServer's 15 (GCDamageSend) has no case.
        // 0x4cf200 (16) and 0x4cfce0 (9C) look at the flag before reading; 0x4d0a30 (17) does not.
        Row(KillExperienceOpcode, std::nullopt, 0x4e3a74, "KillExperience",
            &Route<"se ignora la experiencia (16)", &Protocol::Combat::ReadKillExperience,
                   &Client::Combat::In::ApplyKillExperience,
                   InClear<"la experiencia (16) no llegó cifrada",
                           &Written<&Protocol::Combat::WriteClearKillReport, KillExperienceOpcode>>>),
        Row(DeathOpcode, std::nullopt, 0x4e3ab2, "Death",
            &Route<"se ignora la muerte (17)", &Protocol::Combat::ReadDeath, &Client::Combat::In::ApplyDeath>),
        // 0x4cb750 (from 0x4e39ab), the 1A (0x4cedd0) and the D7: no scene or flag guard.
        Row(ActionOpcode, std::nullopt, 0x4e39a3, "Action",
            &Route<"se ignora la acción (18)", &Protocol::Movement::ReadAction, &Client::Actors::In::ApplyActionReply>),
        // The C3 19 and 1E arrive decrypted with the table's opcode (0xa5 to 0x19, 0xa6 to 0x1e). In clear, 0x4cc530
        // (19) and 0x4ce000 (1E) send the F1 03 with their opcode and nothing more.
        Row(MagicAttackOpcode, std::nullopt, 0x4e39bf, "MagicAttack",
            &Route<"se ignora la skill (19)", &Protocol::Skills::ReadMagicAttack, &Client::Skills::In::ApplyMagicAttack,
                   InClear<"la skill (19) no llegó cifrada",
                           &Written<&Protocol::Skills::WriteClearSkillReport, MagicAttackOpcode>>>),
        Row(MagicAttackCountOpcode, std::nullopt, 0x4e3a05, "MagicAttackCount",
            &Route<"se ignora la skill que pega a varios (1A)", &Protocol::Actors::ReadMagicAttackCount,
                   &Client::Combat::In::ApplyMagicAttackCount>),
        Row(MagicCancelOpcode, std::nullopt, 0x4e3a44, "MagicCancel",
            &Route<"se ignora el fin de la skill (1B)", &Protocol::Skills::ReadMagicCancel,
                   &Client::Skills::In::ApplyMagicCancel>),
        // P-C33: 0x4c6e32 tests the flag before reading the fields.
        Row(TeleportOpcode, std::nullopt, 0x4e3e98, "Teleport",
            &Route<"se ignora el warp (1C)", &Protocol::Movement::ReadTeleport, &In::ReceiveTeleport,
                   InClear<"el warp (1C) no llegó cifrado", &Protocol::Movement::WriteRejectedTeleport>>,
            CopiedToRing),
        Row(DurationMagicOpcode, std::nullopt, 0x4e3a21, "DurationMagic",
            &Route<"se ignora la skill con duración (1E)", &Protocol::Skills::ReadDurationMagic,
                   &Client::Skills::In::ApplyDurationMagic,
                   InClear<"la skill con duración (1E) no llegó cifrada",
                           &Written<&Protocol::Skills::WriteClearSkillReport, DurationMagicOpcode>>>),
        Row(ViewportSummonsOpcode, std::nullopt, 0x4e37e9, "ViewportSummons",
            &Route<"se ignoran los invocados del viewport (1F)", &Protocol::Actors::ReadSummons,
                   &Monsters::In::ApplySummons>),
        Row(FloorItemCreateOpcode, std::nullopt, 0x4e3831, "FloorItemCreate",
            &Route<"se ignoran los ítems del piso (20)", &Protocol::Items::ReadFloorItemsCreate,
                   &Client::Items::In::ApplyFloorItemsCreate>),
        Row(FloorItemDeleteOpcode, std::nullopt, 0x4e3849, "FloorItemDelete",
            &Route<"se ignora el borrado de ítems del piso (21)", &Protocol::Items::ReadFloorItemsDelete,
                   &Client::Items::In::ApplyFloorItemsDelete>),
        Row(PickUpOpcode, std::nullopt, 0x4e389a, "PickUp",
            &Route<"se ignora lo levantado del piso (22)", &Protocol::Items::ReadPickUpResult,
                   &Client::Items::In::ApplyPickUpResult, AnyEncryption, In::PickUpWhenShort>),
        Row(DropOpcode, std::nullopt, 0x4e38b2, "Drop",
            &Route<"se ignora lo tirado al piso (23)", &Protocol::Items::ReadDropResult,
                   &Client::Items::In::ApplyDropResult, AnyEncryption, In::DropWhenShort>),
        // 0x4d1400: in clear, the 24 is answered with C1 06 F1 03 00 16 in C3 and the lock stays (0x4d1432..0x4d1970).
        Row(ItemMoveOpcode, std::nullopt, 0x4e38ca, "ItemMove",
            &Route<"se ignora el movimiento de ítem (24)", &Protocol::Items::ReadItemMoveResult,
                   &Client::Items::In::ApplyItemMoveResult,
                   InClear<"el movimiento de ítem (24) no llegó cifrado", &Protocol::Items::WriteClearItemMoveReport>>,
            CopiedToRing),
        Row(EquipmentShownOpcode, std::nullopt, 0x4e3973, "EquipmentShown",
            &Route<"se ignora el equipo de otro (25)", &Protocol::Actors::ReadEquipmentShown,
                   &Client::Actors::In::ApplyEquipmentShown>),
        // 0x4d3510 (26) and 0x4d3820 (27) arrive in any GameServer scene, also before the F3 03's reply.
        Row(LifeOpcode, std::nullopt, 0x4e3b70, "Life",
            &Route<"se ignora la vida (26)", &Protocol::Items::ReadLifeRefill, &Client::Items::In::ApplyLifeRefill>),
        Row(ManaOpcode, std::nullopt, 0x4e3b88, "Mana",
            &Route<"se ignora el maná (27)", &Protocol::Items::ReadManaRefill, &Client::Items::In::ApplyManaRefill>),
        Row(ItemDeleteOpcode, std::nullopt, 0x4e3ba0, "ItemDelete",
            &Route<"se ignora el borrado de ítem (28)", &Protocol::Items::ReadItemDelete,
                   &Client::Items::In::ApplyItemDelete>),
        Row(ItemSpecialTimeOpcode, std::nullopt, 0x4e3bb8, "ItemSpecialTime",
            &Route<"ignoring the item's time (29)", &Protocol::Player::ReadItemSpecialTime,
                   &Client::Player::In::ApplyItemSpecialTime,
                   AnsweredInClear<"the item's time (29) did not arrive encrypted",
                                   &Client::Player::In::AnswerTheClearItemSpecialTime>>),
        Row(DurabilityOpcode, std::nullopt, 0x4e3ace, "Durability",
            &Route<"se ignora la durabilidad (2A)", &Protocol::Items::ReadDurability,
                   &Client::Items::In::ApplyDurability>,
            CopiedToRing),
        Row(StatFruitOpcode, std::nullopt, 0x4e3bd7, "StatFruit",
            &Route<"se ignora la fruta de stats (2C)", &Protocol::Items::ReadStatFruit,
                   &Client::Items::In::ApplyStatFruit, AnyEncryption, In::StatFruitWhenShort>),
        // 0x4d1e00 looks at the flag before reading, like the 24; the NPC windows that follow (0x4e3c2a..0x4e3d24,
        // 0x4e4692..0x4e4862) do not.
        Row(TalkOpcode, std::nullopt, 0x4e3bef, "Talk",
            &Route<"se ignora lo que abre el NPC (30)", &Protocol::Npc::ReadTalkResult,
                   &In::BoundToTheSession<Protocol::Npc::TalkResult, &Client::Npc::In::ApplyTalkResult>,
                   InClear<"lo que abre el NPC (30) no llegó cifrado", &Protocol::Npc::WriteClearTalkReport>>),
        Row(NpcItemListOpcode, std::nullopt, 0x4e3c0e, "NpcItemList",
            &Route<"se ignora el 31 de las ventanas de los NPC", &Protocol::Npc::ReadItemList,
                   &In::BoundToTheSession<Protocol::Npc::ItemList, &Client::Npc::In::ApplyItemList>, AnyEncryption,
                   OrItsShortForm<&Protocol::Npc::ReadShortItemList,
                                  &In::BoundToTheSession<Protocol::Npc::ItemList, &Client::Npc::In::ApplyItemList>>>),
        Row(BuyOpcode, std::nullopt, 0x4e3c26, "Buy",
            &Route<"se ignora el 32 de las ventanas de los NPC", &Protocol::Npc::ReadBuyResult,
                   &In::BoundToTheSession<Protocol::Npc::BuyResult, &Client::Npc::In::ApplyBuyResult>>),
        Row(SellOpcode, std::nullopt, 0x4e3c6e, "Sell",
            &Route<"se ignora el 33 de las ventanas de los NPC", &Protocol::Npc::ReadSellResult,
                   &In::BoundToTheSession<Protocol::Npc::SellResult, &Client::Npc::In::ApplySellResult>>),
        Row(RepairOpcode, std::nullopt, 0x4e3cd7, "Repair",
            &Route<"se ignora el 34 de las ventanas de los NPC", &Protocol::Npc::ReadRepairResult,
                   &In::BoundToTheSession<Protocol::Npc::RepairResult, &Client::Npc::In::ApplyRepairResult>>),
        // 0x4d4af0: in clear, the 36 is answered with an F1 03 that draws from the CRT, and not read.
        Row(TradeRequestOpcode, std::nullopt, 0x4e3d33, "TradeRequest",
            &Route<"se ignora el pedido de comercio (36)", &Protocol::Social::ReadTradeRequest,
                   &In::ReceiveTradeRequest,
                   AnsweredInClear<"el pedido de comercio (36) no llegó cifrado",
                                   &Client::Social::In::ApplyClearTradeRequest>>),
        Row(TradeResponseOpcode, std::nullopt, 0x4e3d52, "TradeResponse",
            &Route<"se ignora la respuesta del comercio (37)", &Protocol::Social::ReadTradeResponse,
                   &In::BoundToTheSession<Protocol::Social::TradeResponse, &Client::Social::In::ApplyTradeResponse>>),
        Row(TradeItemRemovedOpcode, std::nullopt, 0x4e3d6a, "TradeItemRemoved",
            &Route<"se ignora el ítem que sale del comercio (38)", &Protocol::Social::ReadTradeItemRemoved,
                   &Client::Social::In::ApplyTradeItemRemoved>),
        Row(TradeItemAddedOpcode, std::nullopt, 0x4e3d99, "TradeItemAdded",
            &Route<"se ignora el ítem del comercio (39)", &Protocol::Social::ReadTradeItemAdded,
                   &Client::Social::In::ApplyTradeItemAdded>),
        Row(TradeMoneyOpcode, std::nullopt, 0x4e3dd0, "TradeMoney",
            &Route<"se ignora el zen del comercio (3A)", &Protocol::Social::ReadTradeMoneyResult,
                   &Client::Social::In::ApplyTradeMoneyResult>),
        Row(TradeOtherMoneyOpcode, std::nullopt, 0x4e3df3, "TradeOtherMoney",
            &Route<"se ignora el zen del otro (3B)", &Protocol::Social::ReadTradeOtherMoney,
                   &Client::Social::In::ApplyTradeOtherMoney>),
        Row(TradeOkButtonOpcode, std::nullopt, 0x4e3e0a, "TradeOkButton",
            &Route<"se ignora el OK del comercio (3C)", &Protocol::Social::ReadTradeOkState,
                   &Client::Social::In::ApplyTradeOkState>),
        Row(TradeResultOpcode, std::nullopt, 0x4e3e80, "TradeResult",
            &Route<"se ignora el resultado del comercio (3D)", &Protocol::Social::ReadTradeResult,
                   &Client::Social::In::ApplyTradeResult>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::TitlesSubcode, 0x4e4e3a, "PersonalShop Titles",
            &Route<"se ignora los carteles de las tiendas (3F 00)", &Protocol::PersonalShop::ReadShopTitles,
                   &Client::Social::In::ApplyShopTitles>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::SetPriceSubcode, 0x4e4e3a, "PersonalShop SetPrice",
            &Route<"se ignora el precio que no se puso (3F 01)", &Protocol::PersonalShop::ReadPriceResult,
                   &Client::PersonalShop::In::ApplyPriceResult>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::OpenSubcode, 0x4e4e3a, "PersonalShop Open",
            &Route<"se ignora la tienda propia abierta (3F 02)", &Protocol::PersonalShop::ReadShopCreated,
                   &Client::Social::In::ApplyShopCreated>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::CloseSubcode, 0x4e4e3a, "PersonalShop Close",
            &Route<"se ignora la tienda cerrada (3F 03)", &Protocol::PersonalShop::ReadShopClosed,
                   &Client::Social::In::ApplyShopClosed>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::ItemListSubcode, 0x4e4e3a, "PersonalShop ItemList",
            &Route<"se ignora la lista de la tienda de otro (3F 05)", &Protocol::PersonalShop::ReadShopItemList,
                   &In::ReceiveShopItemList>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::BuySubcode, 0x4e4e3a, "PersonalShop Buy",
            &Route<"se ignora la compra en una tienda (3F 06)", &Protocol::PersonalShop::ReadShopPurchase,
                   &Client::PersonalShop::In::ApplyShopPurchase>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::NoticeSubcode, 0x4e4e3a, "PersonalShop Notice",
            &Route<"se ignora el aviso de la tienda (3F 08)", &Protocol::PersonalShop::ReadShopNotice,
                   &Client::Social::In::ApplyShopNotice>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::TitleSubcode, 0x4e4e3a, "PersonalShop Title",
            &Route<"se ignora el cartel de otro (3F 10)", &Protocol::PersonalShop::ReadShopTitle,
                   &Client::Social::In::ApplyOtherShopTitle>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::OwnerLeftSubcode, 0x4e4e3a, "PersonalShop OwnerLeft",
            &Route<"se ignora la tienda ajena que se cierra (3F 12)", &Protocol::PersonalShop::ReadShopOwnerLeft,
                   &Client::Social::In::ApplyShopOwnerLeft>),
        Row(PersonalShopOpcode, Protocol::PersonalShop::RefreshSubcode, 0x4e4e3a, "PersonalShop Refresh",
            &Route<"se ignora la lista que se renueva (3F 13)", &Protocol::PersonalShop::ReadShopRefresh,
                   &Client::PersonalShop::In::ApplyShopRefresh>),
        Row(PartyRequestOpcode, std::nullopt, 0x4e3f41, "PartyRequest",
            &Route<"se ignora la invitación a la party (40)", &Protocol::Party::ReadPartyRequest,
                   &Client::Social::In::ApplyPartyRequest>),
        Row(PartyRequestResultOpcode, std::nullopt, 0x4e3f6f, "PartyRequestResult",
            &Route<"se ignora la respuesta de la party (41)", &Protocol::Party::ReadPartyRequestResult,
                   &Client::Social::In::ApplyPartyRequestResult>),
        Row(PartyListOpcode, std::nullopt, 0x4e4083, "PartyList",
            &Route<"se ignora la lista de la party (42)", &Protocol::Party::ReadPartyList,
                   &Client::Social::In::ApplyPartyList>),
        Row(PartyLeaveOpcode, std::nullopt, 0x4e409b, "PartyLeave",
            &Route<"se ignora la salida de la party (43)", &Protocol::Party::ReadPartyLeft,
                   &Client::Social::In::ApplyPartyLeft>),
        Row(PartyLifeOpcode, std::nullopt, 0x4e4174, "PartyLife",
            &Route<"se ignora la vida de la party (44)", &Protocol::Party::ReadPartyLife,
                   &Client::Social::In::ApplyPartyLife>),
        Row(TransformedOpcode, std::nullopt, 0x4e3801, "Transformed",
            &Route<"se ignoran los transformados del viewport (45)", &Protocol::Actors::ReadTransformed,
                   &Client::Actors::In::ApplyTransformed, AnyEncryption,
                   OrItsShortForm<&Protocol::Actors::ReadShortTransformed, &Client::Actors::In::ApplyTransformed>>),
        Row(MapAttributesOpcode, std::nullopt, 0x4e41d1, "MapAttributes",
            RoutedEvent<"se ignora el paquete de evento 46">),
        Row(ItemAcquiredOpcode, std::nullopt, 0x4e41e9, "ItemAcquired",
            RoutedEvent<"se ignora el paquete de evento 47">),
        Row(ActorEffectOpcode, std::nullopt, 0x4e4201, "ActorEffect",
            &Route<"se ignora el efecto del personaje (48)", &Protocol::Skills::ReadActorEffect,
                   &Client::Skills::In::ApplyActorEffect>),
        Row(GuildJoinRequestOpcode, std::nullopt, 0x4e4219, "GuildJoinRequest", RoutedGuild),
        Row(GuildJoinResultOpcode, std::nullopt, 0x4e4231, "GuildJoinResult", RoutedGuild),
        Row(GuildMemberListOpcode, std::nullopt, 0x4e4249, "GuildMemberList", RoutedGuild),
        Row(GuildLeaveResultOpcode, std::nullopt, 0x4e4261, "GuildLeaveResult", RoutedGuild),
        Row(GuildMasterQuestionOpcode, std::nullopt, 0x4e4279, "GuildMasterQuestion", RoutedGuild),
        Row(GuildCreateOpcode, std::nullopt, 0, "GuildCreate", SentOnly{}),
        Row(GuildCreateResultOpcode, std::nullopt, 0x4e4297, "GuildCreateResult", RoutedGuild),
        Row(ViewportGuildDeleteOpcode, std::nullopt, 0x4e42f0, "ViewportGuildDelete", RoutedGuild),
        Row(GuildWarRequestResultOpcode, std::nullopt, 0x4e436a, "GuildWarRequestResult", RoutedGuild),
        Row(GuildWarRequestOpcode, std::nullopt, 0x4e4382, "GuildWarRequest", RoutedGuild),
        Row(GuildWarStartOpcode, std::nullopt, 0x4e43d0, "GuildWarStart", RoutedGuild),
        Row(GuildWarEndOpcode, std::nullopt, 0x4e43e8, "GuildWarEnd", RoutedGuild),
        Row(GuildWarScoreOpcode, std::nullopt, 0x4e4400, "GuildWarScore", RoutedGuild),
        Row(ViewportGuildOpcode, std::nullopt, 0x4e42af, "ViewportGuild", RoutedGuild),
        Row(GuildInfoOpcode, std::nullopt, 0x4e42c7, "GuildInfo", RoutedGuild),
        Row(ViewportUnionOpcode, std::nullopt, 0x4e44aa, "ViewportUnion", RoutedGuild),
        Row(ViewportObjectsOpcode, std::nullopt, 0x4e4643, "ViewportObjects",
            &Route<"se ignoran los objetos del viewport (68)", &Protocol::Actors::ReadObjects,
                   &Monsters::In::ApplyViewportObjects>),
        Row(SkillTargetOpcode, std::nullopt, 0x4e39e2, "SkillTarget",
            &Route<"se ignora el blanco de la skill (69)", &Protocol::Skills::ReadSkillTarget,
                   &Client::Skills::In::ApplySkillTarget>),
        Row(PingOpcode, std::nullopt, 0x4e465b, "Ping",
            &Route<"ignoring the ping (71)", &Protocol::Session::ReadPing, &In::AnswerThePing>),
        // 0x4d5b10: encrypted, nothing; in clear, the F1 03 with 0xf1 (static, 08, P-C263).
        Row(Report73Opcode, std::nullopt, 0x4e4673, "Report73",
            &OnlyTheEncryption<InClear<"el 73 no llegó cifrado", &Written<&Protocol::Skills::WriteClearSkillReport,
                                                                          Protocol::Skills::Report73Head>>>),
        Row(WarehouseMoneyOpcode, std::nullopt, 0x4e4692, "WarehouseMoney",
            &Route<"se ignora el 81 de las ventanas de los NPC", &Protocol::Npc::ReadWarehouseMoney,
                   &In::BoundToTheSession<Protocol::Npc::WarehouseMoney, &Client::Npc::In::ApplyWarehouseMoney>>),
        Row(WarehouseCloseOpcode, std::nullopt, 0x4e4819, "WarehouseClose",
            &Route<"se ignora el 82 de las ventanas de los NPC", &Protocol::Npc::ReadNpcWindowClosed,
                   &In::BoundToTheSession<Protocol::Npc::NpcWindowClosed, &Client::Npc::In::ApplyNpcWindowClosed>>),
        Row(WarehouseStateOpcode, std::nullopt, 0x4e46df, "WarehouseState",
            &Route<"se ignora el 83 de las ventanas de los NPC", &Protocol::Npc::ReadWarehouseState,
                   &In::BoundToTheSession<Protocol::Npc::WarehouseState, &Client::Npc::In::ApplyWarehouseState>>),
        Row(ChaosMixOpcode, std::nullopt, 0x4e4801, "ChaosMix",
            &Route<"se ignora el 86 de las ventanas de los NPC", &Protocol::Npc::ReadChaosMixResult,
                   &In::BoundToTheSession<Protocol::Npc::ChaosMixResult, &Client::Npc::In::ApplyChaosMixResult>>),
        Row(ChaosBoxCloseOpcode, std::nullopt, 0x4e4819, "ChaosBoxClose",
            &Route<"se ignora el 87 de las ventanas de los NPC", &Protocol::Npc::ReadNpcWindowClosed,
                   &In::BoundToTheSession<Protocol::Npc::NpcWindowClosed, &Client::Npc::In::ApplyNpcWindowClosed>>),
        Row(DevilSquareEntryOpcode, std::nullopt, 0x4e4870, "DevilSquareEntry",
            RoutedEvent<"se ignora el paquete de evento 90">),
        Row(EventOpenTimeOpcode, std::nullopt, 0x4e4918, "EventOpenTime",
            RoutedEvent<"se ignora el paquete de evento 91">),
        Row(EventCountdownOpcode, std::nullopt, 0x4e4930, "EventCountdown",
            RoutedEvent<"se ignora el paquete de evento 92">),
        Row(EventResultOpcode, std::nullopt, 0x4e4959, "EventResult", RoutedEvent<"se ignora el paquete de evento 93">),
        Row(EventChipInfoOpcode, std::nullopt, 0x4e49bc, "EventChipInfo",
            RoutedEvent<"se ignora el paquete de evento 94">),
        Row(EventChipCountOpcode, std::nullopt, 0x4e49d4, "EventChipCount",
            RoutedEvent<"se ignora el paquete de evento 95">),
        Row(MutoNumbersOpcode, std::nullopt, 0x4e49fb, "MutoNumbers", RoutedEvent<"se ignora el paquete de evento 96">),
        Row(EventWindowLeaveOpcode, std::nullopt, 0, "EventWindowLeave", SentOnly{}),
        Row(MutoNumberRequestOpcode, std::nullopt, 0, "MutoNumberRequest", SentOnly{}),
        Row(EventDialogOpcode, std::nullopt, 0x4e4a40, "EventDialog", RoutedEvent<"se ignora el paquete de evento 99">),
        Row(BloodCastleEntryOpcode, std::nullopt, 0x4e4981, "BloodCastleEntry",
            RoutedEvent<"se ignora el paquete de evento 9A">),
        Row(EventPlayStateOpcode, std::nullopt, 0x4e4999, "EventPlayState",
            RoutedEvent<"se ignora el paquete de evento 9B">),
        Row(ExtendedKillExperienceOpcode, std::nullopt, 0x4e3a93, "ExtendedKillExperience",
            &Route<"se ignora la experiencia (9C)", &Protocol::Combat::ReadExtendedKillExperience,
                   &Client::Combat::In::ApplyKillExperience,
                   InClear<"la experiencia (9C) no llegó cifrada",
                           &Written<&Protocol::Combat::WriteClearKillReport, ExtendedKillExperienceOpcode>>>),
        Row(SerialResultOpcode, std::nullopt, 0x4e4a86, "SerialResult",
            RoutedEvent<"se ignora el paquete de evento 9D">),
        Row(EventSoundOpcode, std::nullopt, 0x4e4ad4, "EventSound", RoutedEvent<"se ignora el paquete de evento 9E">),
        // 0x4e4b3a..0x4e4bf2: the quests, with no scene guard and no encryption check.
        Row(QuestFlagOpcode, std::nullopt, 0x4e4b3a, "QuestFlag",
            &Route<"se ignora el 9F de las misiones", &Protocol::Quests::ReadQuestFlag,
                   &Client::Quests::In::ApplyQuestFlag>),
        Row(QuestListOpcode, std::nullopt, 0x4e4b6d, "QuestList",
            &Route<"se ignora la lista de las misiones (A0)", &Protocol::Quests::ReadQuestList,
                   &Client::Quests::In::ApplyQuestList>),
        Row(QuestStateOpcode, std::nullopt, 0x4e4b9f, "QuestState",
            &Route<"se ignora el estado de una misión (A1)", &Protocol::Quests::ReadQuestState,
                   &In::BoundToTheSession<Protocol::Quests::QuestStateChange, &Client::Quests::In::ApplyQuestState>>),
        Row(SetQuestOpcode, std::nullopt, 0x4e4ba9, "SetQuest",
            &Route<"se ignora la respuesta del A2", &Protocol::Quests::ReadSetQuestResult,
                   &In::BoundToTheSession<Protocol::Quests::SetQuestResult, &Client::Quests::In::ApplySetQuestResult>>),
        Row(QuestResultOpcode, std::nullopt, 0x4e4bf2, "QuestResult",
            &Route<"se ignora el premio de una misión (A3)", &Protocol::Quests::ReadQuestResult,
                   &Client::Quests::In::ApplyQuestResult>),
        // 0x4e4c0a, 0x4e4c42 and 0x4e4ca1: the hero's raven's order, a Dark Lord raven's attack and a pet's
        // information, with no encryption check.
        Row(PetOrderOpcode, std::nullopt, 0x4e4c0a, "PetOrder",
            &Route<"se ignora la orden del cuervo (A7)", &Protocol::Pets::ReadPetOrder,
                   &Client::Pets::In::ApplyPetOrder>),
        Row(PetAttackOpcode, std::nullopt, 0x4e4c42, "PetAttack",
            &Route<"se ignora el ataque del cuervo (A8)", &Protocol::Pets::ReadPetAttack,
                   &Client::Pets::In::ApplyPetAttack>),
        Row(PetInfoOpcode, std::nullopt, 0x4e4ca1, "PetInfo",
            &Route<"se ignora la información de la mascota (A9)", &Protocol::Pets::ReadPetInfoReply,
                   &Client::Pets::In::ApplyPetInfo>),
        Row(DuelStartOpcode, std::nullopt, 0x4e4cf8, "DuelStart",
            &Route<"se ignora el comienzo del duelo (AA)", &Protocol::Social::ReadDuelStart,
                   &Client::Social::In::ApplyDuelStart>),
        Row(DuelEndOpcode, std::nullopt, 0x4e4d10, "DuelEnd",
            &Route<"se ignora el fin del duelo (AB)", &Protocol::Social::ReadDuelEnd,
                   &Client::Social::In::ApplyDuelEnd>),
        Row(DuelRequestOpcode, std::nullopt, 0x4e4d75, "DuelRequest",
            &Route<"se ignora el pedido de duelo (AC)", &Protocol::Social::ReadDuelRequest,
                   &Client::Social::In::ApplyDuelRequest>),
        Row(DuelScoreOpcode, std::nullopt, 0x4e4dd1, "DuelScore",
            &Route<"se ignora los puntos del duelo (AD)", &Protocol::Social::ReadDuelScore,
                   &Client::Social::In::ApplyDuelScore>),
        Row(ChaosCastleOpcode, ChaosCastle::EntrySubcode, 0x4e5032, "ChaosCastle Entry",
            RoutedEvent<"se ignora el paquete de evento AF">),
        Row(TargetTeleportOpcode, std::nullopt, 0, "TargetTeleport", SentOnly{}),
        Row(MapServerOpcode, MapServer::MoveSubcode, 0x4e5056, "MapServer Move",
            &Flow<&Client::FrontEnd::In::OnMapServerMove>),
        // The B2's table 0x4e6140: 0x0A..0x0F, 0x1B and 0x1C go to the default (0x4e5b4a).
        Row(CastleOpcode, Castle::StateSubcode, 0x4e5099, "Castle State", RoutedCastle),
        Row(CastleOpcode, Castle::RegisterSubcode, 0x4e5099, "Castle Register", RoutedCastle),
        Row(CastleOpcode, Castle::GiveUpSubcode, 0x4e5099, "Castle GiveUp", RoutedCastle),
        Row(CastleOpcode, Castle::RegistrationSubcode, 0x4e5099, "Castle Registration", RoutedCastle),
        Row(CastleOpcode, Castle::RegisterMarkSubcode, 0x4e5099, "Castle RegisterMark", RoutedCastle),
        Row(CastleOpcode, Castle::NpcBuySubcode, 0x4e5099, "Castle NpcBuy", RoutedCastle),
        Row(CastleOpcode, Castle::NpcRepairSubcode, 0x4e5099, "Castle NpcRepair", RoutedCastle),
        Row(CastleOpcode, Castle::NpcUpgradeSubcode, 0x4e5099, "Castle NpcUpgrade", RoutedCastle),
        Row(CastleOpcode, Castle::TaxInfoSubcode, 0x4e5099, "Castle TaxInfo", RoutedCastle),
        Row(CastleOpcode, Castle::TaxRateSubcode, 0x4e5099, "Castle TaxRate", RoutedCastle),
        Row(CastleOpcode, Castle::MoneyOutSubcode, 0x4e5099, "Castle MoneyOut", RoutedCastle),
        Row(CastleOpcode, Network::Subcode{0x11}, 0x4e5099, "Castle 11", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x12}, 0x4e5099, "Castle 12", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x13}, 0x4e5099, "Castle 13", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x14}, 0x4e5099, "Castle 14", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x15}, 0x4e5099, "Castle 15", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x16}, 0x4e5099, "Castle 16", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x17}, 0x4e5099, "Castle 17", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x18}, 0x4e5099, "Castle 18", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x19}, 0x4e5099, "Castle 19", RoutedBattle),
        Row(CastleOpcode, Castle::SiegeFlagsSubcode, 0x4e5099, "Castle SiegeFlags", RoutedCastle),
        Row(CastleOpcode, Castle::CommandSubcode, 0x4e5099, "Castle Command", RoutedBattle),
        Row(CastleOpcode, Network::Subcode{0x1e}, 0x4e5099, "Castle 1E", RoutedBattle),
        Row(CastleOpcode, Castle::HuntZoneGateSubcode, 0x4e5099, "Castle HuntZoneGate", RoutedCastle),
        Row(CastleOpcode, Castle::SwitchHolderSubcode, 0x4e5099, "Castle SwitchHolder", RoutedBattle),
        Row(CastleNpcListOpcode, std::nullopt, 0x4e5795, "CastleNpcList", RoutedCastle),
        Row(SiegeGuildListOpcode, std::nullopt, 0x4e57ad, "SiegeGuildList", RoutedCastle),
        Row(RegisteredGuildListOpcode, std::nullopt, 0x4e57c5, "RegisteredGuildList", RoutedCastle),
        Row(SiegeMinimapOpcode, std::nullopt, 0x4e57dd, "SiegeMinimap", RoutedCastle),
        Row(SiegeWeaponOpcode, Network::Subcode{0x00}, 0x4e580d, "SiegeWeapon 00", RoutedBattle),
        Row(SiegeWeaponOpcode, SiegeWeapon::UseSubcode, 0x4e580d, "SiegeWeapon Use", RoutedBattle),
        Row(SiegeWeaponOpcode, Network::Subcode{0x02}, 0x4e580d, "SiegeWeapon 02", RoutedBattle),
        Row(KillCountOpcode, KillCount::CountSubcode, 0x4e5880, "KillCount Count", RoutedCastle),
        // 0x4e58b0's table 0x4e61f8: 00, 04 and from 06 on go to the default.
        Row(CastleInfoOpcode, CastleInfo::NpcLevelSubcode, 0x4e58b0, "CastleInfo NpcLevel", RoutedBattle),
        Row(CastleInfoOpcode, CastleInfo::OwnerMarkSubcode, 0x4e58b0, "CastleInfo OwnerMark", RoutedBattle),
        Row(CastleInfoOpcode, CastleInfo::HuntZoneInfoSubcode, 0x4e58b0, "CastleInfo HuntZoneInfo", RoutedBattle),
        Row(CastleInfoOpcode, CastleInfo::HuntZoneEntrySubcode, 0x4e58b0, "CastleInfo HuntZoneEntry", RoutedBattle),
        Row(ActorFieldOpcode, std::nullopt, 0x4e5929, "ActorField", RoutedBattle),
        Row(SiegeMinimapMembersOpcode, std::nullopt, 0x4e57f5, "SiegeMinimapMembers", RoutedBattle),
        Row(JewelMixOpcode, JewelMix::MixSubcode, 0x4e4547, "JewelMix Mix",
            RoutedEvent<"se ignora el paquete de evento BC">),
        Row(JewelMixOpcode, JewelMix::UnmixSubcode, 0x4e4547, "JewelMix Unmix",
            RoutedEvent<"se ignora el paquete de evento BC">),
        Row(CrywolfOpcode, Crywolf::StateSubcode, 0x4e5941, "Crywolf State", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::AltarsSubcode, 0x4e5941, "Crywolf Altars", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::ContractSubcode, 0x4e5941, "Crywolf Contract", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::TimerSubcode, 0x4e5941, "Crywolf Timer", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::BossSubcode, 0x4e5941, "Crywolf Boss", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::RankSubcode, 0x4e5941, "Crywolf Rank", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::RankingSubcode, 0x4e5941, "Crywolf Ranking", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::ChaosBoxSubcode, 0x4e5941, "Crywolf ChaosBox", RoutedCrywolf),
        Row(CrywolfOpcode, Crywolf::EffectSubcode, 0x4e5941, "Crywolf Effect", RoutedCrywolf),
        // 0x4e5a4e..0x4e5b42: the friends (C0 to C4), the letters (C5 to C8) and the chat with a friend (CA and CB),
        // with no scene guard and no encryption check.
        Row(FriendListOpcode, std::nullopt, 0x4e5a4e, "FriendList",
            &Route<"se ignora la lista de amigos (C0)", &Protocol::Messenger::ReadFriendList,
                   &Client::Messenger::In::ApplyFriendList>),
        Row(FriendAddOpcode, std::nullopt, 0x4e5a66, "FriendAdd",
            &Route<"se ignora el resultado de agregar un amigo (C1)", &Protocol::Messenger::ReadFriendAddResult,
                   &Client::Messenger::In::ApplyFriendAddResult>),
        Row(FriendRequestOpcode, std::nullopt, 0x4e5a7e, "FriendRequest",
            &Route<"se ignora el pedido de amistad (C2)", &Protocol::Messenger::ReadFriendRequest,
                   &Client::Messenger::In::ApplyFriendRequest>),
        Row(FriendDeleteOpcode, std::nullopt, 0x4e5a96, "FriendDelete",
            &Route<"se ignora el resultado de borrar un amigo (C3)", &Protocol::Messenger::ReadFriendDeleteResult,
                   &Client::Messenger::In::ApplyFriendDeleteResult>),
        Row(FriendStateOpcode, std::nullopt, 0x4e5aae, "FriendState",
            &Route<"se ignora el estado de un amigo (C4)", &Protocol::Messenger::ReadFriendState,
                   &Client::Messenger::In::ApplyFriendState>),
        Row(LetterSendOpcode, std::nullopt, 0x4e5ac6, "LetterSend",
            &Route<"se ignora el resultado de mandar una carta (C5)", &Protocol::Messenger::ReadLetterSendResult,
                   &Client::Messenger::In::ApplyLetterSendResult>),
        Row(LetterListOpcode, std::nullopt, 0x4e5ade, "LetterList",
            &Route<"se ignora una carta de la lista (C6)", &Protocol::Messenger::ReadLetterRow,
                   &Client::Messenger::In::ApplyLetterRow>),
        Row(LetterReadOpcode, std::nullopt, 0x4e5af6, "LetterRead",
            &Route<"se ignora la carta para leer (C7)", &Protocol::Messenger::ReadLetterRead,
                   &Client::Messenger::In::ApplyLetterRead>),
        Row(LetterDeleteOpcode, std::nullopt, 0x4e5b0e, "LetterDelete",
            &Route<"se ignora el resultado de borrar una carta (C8)", &Protocol::Messenger::ReadLetterDeleteResult,
                   &Client::Messenger::In::ApplyLetterDeleteResult>),
        Row(LetterListRequestOpcode, std::nullopt, 0, "LetterListRequest", SentOnly{}),
        Row(RoomRequestOpcode, std::nullopt, 0x4e5b26, "RoomRequest",
            &Route<"se ignora la sala del chat con un amigo (CA)", &Protocol::Messenger::ReadRoomAnswer,
                   &Client::Messenger::In::ApplyRoomAnswer>),
        Row(RoomInviteOpcode, std::nullopt, 0x4e5b3e, "RoomInvite",
            &Route<"se ignora el resultado de invitar al chat (CB)", &Protocol::Messenger::ReadInviteResult,
                   &Client::Messenger::In::ApplyInviteResult>),
        Row(NoticeAnswerOpcode, std::nullopt, 0, "NoticeAnswer", SentOnly{}),
        Row(WalkOpcode, std::nullopt, 0x4e36fa, "Walk",
            &Route<"se ignora el movimiento (D3)", &Protocol::Movement::ReadWalk, &Client::Actors::In::ApplyWalkReply>),
        Row(AttackOpcode, std::nullopt, 0x4e398b, "Attack",
            &Route<"se ignora el daño (D7)", &Protocol::Movement::ReadDamage, &Client::Actors::In::ApplyDamageReply>),
        Row(PositionOpcode, std::nullopt, 0x4e3716, "Position",
            &Route<"se ignora la posición de otro (DF)", &Protocol::Actors::ReadPosition,
                   &Client::Actors::In::ApplyViewportPosition>),
        Row(GuildAssignResultOpcode, std::nullopt, 0x4e442c, "GuildAssignResult", RoutedGuild),
        Row(RelationshipRequestOpcode, std::nullopt, 0x4e4444, "RelationshipRequest", RoutedGuild),
        Row(RelationshipResultOpcode, std::nullopt, 0x4e446e, "RelationshipResult", RoutedGuild),
        Row(UnionListOpcode, std::nullopt, 0x4e452f, "UnionList", RoutedGuild),
        Row(UnionKickOpcode, std::nullopt, 0x4e4486, "UnionKick", RoutedGuild),
        Row(JoinOpcode, Join::HelloSubcode, 0x4e2b59, "Join Hello", &Flow<&Client::FrontEnd::In::OnGameHello>),
        Row(JoinOpcode, Join::LoginSubcode, 0x4e2b6e, "Join Login", &Flow<&Client::FrontEnd::In::OnLoginResult>),
        Row(JoinOpcode, Join::LogoutSubcode, 0x4e2d80, "Join Logout", &Flow<&Client::FrontEnd::In::OnLogoutResult>),
        Row(JoinOpcode, Join::DecryptErrorSubcode, 0x4e2df4, "Join PasswordQuestion",
            &Flow<&Client::FrontEnd::In::OnPasswordQuestion>),
        Row(JoinOpcode, Join::PasswordAnswerSubcode, 0x4e2e74, "Join PasswordAnswer",
            &Flow<&Client::FrontEnd::In::OnPasswordAnswer>),
        Row(JoinOpcode, Join::PasswordChangeSubcode, 0x4e2f24, "Join PasswordChange",
            &Flow<&Client::FrontEnd::In::OnPasswordChangeResult>),
        Row(JoinOpcode, Join::AccountCreationSubcode, 0x4e2d9c, "Join AccountCreation",
            &Flow<&Client::FrontEnd::In::OnAccountCreationResult>),
        Row(CharacterOpcode, Character::ListSubcode, 0x4e2f93, "Character List",
            &Flow<&Client::FrontEnd::In::OnCharacterList>),
        Row(CharacterOpcode, Character::CreateSubcode, 0x4e2f93, "Character Create",
            &Flow<&Client::FrontEnd::In::OnCreateResult>),
        Row(CharacterOpcode, Character::DeleteSubcode, 0x4e2f93, "Character Delete",
            &Flow<&Client::FrontEnd::In::OnDeleteResult>),
        Row(CharacterOpcode, Character::SelectSubcode, 0x4e2f93, "Character Select",
            &Flow<&Client::FrontEnd::In::OnWorldEntryReply>),
        // 0x4c4b80 takes only the packet: it does not look at the flag.
        Row(CharacterOpcode, Character::RegenSubcode, 0x4e2f93, "Character Regen",
            &Route<"se ignora la reaparición (F3 04)", &Protocol::Movement::ReadRegen, &In::ReceiveRegen>),
        Row(CharacterOpcode, Character::LevelUpSubcode, 0x4e2f93, "Character LevelUp",
            &Route<"se ignora la subida de nivel (F3 05)", &Protocol::Skills::ReadLevelUp,
                   &Client::Skills::In::ApplyLevelUp>),
        Row(CharacterOpcode, Character::LevelUpPointSubcode, 0x4e2f93, "Character LevelUpPoint",
            &Route<"se ignora el punto de subir de nivel (F3 06)", &Protocol::Player::ReadLevelUpPointResult,
                   &Client::Player::In::ApplyLevelUpPointResult>),
        Row(CharacterOpcode, Character::PoisonDamageSubcode, 0x4e2f93, "Character PoisonDamage",
            &Route<"ignoring the poison damage (F3 07)", &Protocol::Player::ReadPoisonDamage,
                   &Client::Player::In::ApplyPoisonDamage>),
        Row(CharacterOpcode, Character::PkLevelSubcode, 0x4e2f93, "Character PkLevel",
            &Route<"se ignora el estado de PK (F3 08)", &Protocol::Player::ReadPkLevel,
                   &Client::Actors::In::ApplyPkLevel>),
        Row(CharacterOpcode, Character::InventoryListSubcode, 0x4e2f93, "Character InventoryList",
            &Flow<&Client::FrontEnd::In::OnInventoryReply>),
        Row(CharacterOpcode, Character::SkillListSubcode, 0x4e2f93, "Character SkillList",
            &Route<"se ignora la lista de skills (F3 11)", &Protocol::Skills::ReadSkillList,
                   &Client::Skills::In::ApplySkillList>),
        Row(CharacterOpcode, Character::EquipmentChangeSubcode, 0x4e2f93, "Character EquipmentChange",
            &Route<"se ignora el equipo de otro (F3 13)", &Protocol::Items::ReadEquipmentChange,
                   &Client::Items::In::ApplyEquipmentChange>),
        Row(CharacterOpcode, Character::ItemPutSubcode, 0x4e2f93, "Character ItemPut",
            &Route<"se ignora el ítem puesto (F3 14)", &Protocol::Items::ReadItemPut,
                   &Client::Items::In::ApplyItemPut>),
        Row(CharacterOpcode, Character::SummonLifeSubcode, 0x4e2f93, "Character SummonLife",
            &Route<"se ignora la vida del invocado (F3 20)", &Protocol::Skills::ReadSummonLife,
                   &Client::Skills::In::ApplySummonLife>),
        Row(CharacterOpcode, Character::EventTimeSubcode, 0x4e2f93, "Character EventTime",
            RoutedEvent<"se ignora el paquete de evento F3">),
        Row(CharacterOpcode, Character::SoccerScoreSubcode, 0x4e2f93, "Character SoccerScore",
            RoutedEvent<"se ignora el paquete de evento F3">),
        Row(CharacterOpcode, Character::GuildWarOutcomeSubcode, 0x4e2f93, "Character GuildWarOutcome",
            RoutedEvent<"se ignora el paquete de evento F3">),
        Row(CharacterOpcode, Character::OptionDataSubcode, 0x4e2f93, "Character OptionData",
            &Route<"se ignoran las opciones (F3 30)", &Protocol::Player::ReadOptionData,
                   &Client::Chat::In::ApplyOptionData>),
        Row(CharacterOpcode, Character::ServerCommandSubcode, 0x4e2f93, "Character ServerCommand",
            RoutedEvent<"se ignora el paquete de evento F3">),
    };
    static_assert(EachCodeHasOneRow(Rows));
    return Rows;
}
} // namespace Client::Session
