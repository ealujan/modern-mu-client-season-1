#pragma once

namespace Client::CastleSiege
{
struct CastleSiegeState;
} // namespace Client::CastleSiege

namespace Client::ChaosMix
{
struct ChaosMixState;
} // namespace Client::ChaosMix

namespace Client::Chat
{
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Events
{
struct EventsState;
} // namespace Client::Events

namespace Client::Guild
{
struct GuildState;
} // namespace Client::Guild

namespace Client::Items
{
struct ItemsState;
} // namespace Client::Items

namespace Client::Movement
{
struct GameMovementState;
} // namespace Client::Movement

namespace Client::Npc
{
struct NpcWindowState;
} // namespace Client::Npc

namespace Client::PersonalShop
{
struct ShopSignsPorts;
} // namespace Client::PersonalShop

namespace Client::Pets
{
struct PetWindowState;
} // namespace Client::Pets

namespace Client::Quests
{
struct QuestState;
} // namespace Client::Quests

namespace Client::Party
{
struct PartyWindowState;
} // namespace Client::Party

namespace Client::Social
{
struct SocialState;
} // namespace Client::Social

namespace Client::Tables
{
struct TablesState;
} // namespace Client::Tables

namespace Client::Ui
{
struct SlidesPorts;
struct DialogPorts;
struct CursorPorts;
} // namespace Client::Ui

namespace Client::Warehouse
{
struct KeypadPorts;
} // namespace Client::Warehouse

namespace Client::Hud
{
struct BarPorts;
struct CharacterPorts;
struct CommandsPorts;
struct FriendIconsPorts;
struct HeroNoticesPorts;
struct GridNumbersPorts;
struct InventoryPorts;
struct MapBannerPorts;
struct MovePorts;
struct PersonalShopPorts;
struct TradePorts;
struct WorldLabelPorts;

// The other modules' states that the HUD steps and draws.
struct ModuleStates
{
    Chat::ChatRuntime& chat;
    ChaosMix::ChaosMixState& chaosMix;
    Items::ItemsState& items;
    CastleSiege::CastleSiegeState& castle;
    Guild::GuildState& guild;
    Npc::NpcWindowState& npcWindows;
    Events::EventsState& events;
    Social::SocialState& social;
    Quests::QuestState& quest;
    Pets::PetWindowState& petWindow;
    Movement::GameMovementState& movement;
    const Tables::TablesState& tables;
    // The party's documents (stage 3's life bars): the same state the party's panel holds.
    Party::PartyWindowState& partyWindow;
    // The bar's documents, if the scene has them: the steps and the helps ask their zones, and each stage of the bar
    // shows them its layer.
    const BarPorts* bar = nullptr;
    // The inventory's documents, if the scene has them: they place the window and see its view at stages 18 and 28.
    const InventoryPorts* inventory = nullptr;
    // The other grids' numbers' document, if the scene has it: it sees their view at stage 28.
    const GridNumbersPorts* gridNumbers = nullptr;
    // The trade's document, if the scene has it: it sees the window's view at stage 18 and gives back its layout.
    const TradePorts* trade = nullptr;
    // The personal shops' document, the same.
    const PersonalShopPorts* personalShop = nullptr;
    // The warehouse keypad's document, if the scene has it: it sees the keypad's view at stage 30 and gives back its
    // layout.
    const Warehouse::KeypadPorts* keypad = nullptr;
    // The commands' document, if the scene has it: it places the window and sees its view at stage 18.
    const CommandsPorts* commands = nullptr;
    // The character window's document, if the scene has it: it sees the window's view and gives back its layout.
    const CharacterPorts* character = nullptr;
    // The bar's friends icons' document, if the scene has it: it sees their view at stage 29.
    const FriendIconsPorts* friendIcons = nullptr;
    // The notices' documents, if the scene has them: stages 6 to 10 show them their views.
    const HeroNoticesPorts* heroNotices = nullptr;
    // The slide banner's document, if the scene has it: stage 15 shows it its view.
    const Ui::SlidesPorts* slides = nullptr;
    // The shop signs' document, if the scene has it: stage 13 shows it its view.
    const PersonalShop::ShopSignsPorts* shopSigns = nullptr;
    // The dialogs' documents, if the scene has them: they see the dialog's view at stage "dialogs".
    const Ui::DialogPorts* dialogs = nullptr;
    // The /move window's document, if the scene has it: it sees the window's view at the overlays.
    const MovePorts* move = nullptr;
    // The cursor's document, if the scene has it: it sees the view at each of the two cursors.
    const Ui::CursorPorts* cursor = nullptr;
    // The map banner's document, if the scene has it: it sees the view at stage 19.
    const MapBannerPorts* mapBanner = nullptr;
    // The labels over the world, if the scene has them: stages 1 and 2 of the 2D pass and stage 5 show them their
    // views.
    const WorldLabelPorts* worldLabels = nullptr;
};
} // namespace Client::Hud
