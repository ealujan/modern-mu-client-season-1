#pragma once

#include "Kernel/WindowLayouts.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The bottom bar as plain data (interface step 4): what the HUD's stages 20, 23, 24 and 29 read of the game, in their
// order and with their rand(), for the bar's documents to show. Texts in UTF-8, as the game composes them; an icon is
// a kind and a cell, not a texture or a color.
namespace Client::Hud
{
struct BarHelp
{
    bool shown = false;
    std::string text;
};

struct BarOrb
{
    // As the orb clamps it.
    int value = 0;
    int maximum = 0;
    // 0x5a9796's fraction, NaN with a maximum of 0.
    float missing = 0.0f;
    BarHelp help;
};

// BarSkill::art's kinds: Interface\Skill.jpg, Skill2.jpg and command.jpg.
inline constexpr std::string_view SkillArt = "skill";
inline constexpr std::string_view Skill2Art = "skill2";
inline constexpr std::string_view CommandArt = "command";

// A skill icon: the bar's, one of the list's, or a raven order.
struct BarSkill
{
    // "skill", "skill2" or "command" (Interface\Skill.jpg, Skill2.jpg, command.jpg); none without a skill.
    std::string art;
    // In its 8-column atlas.
    int cell = 0;
    // The hero's skill.
    bool chosen = false;
    // Drawn tinted (IsTheSkillTinted).
    bool unusable = false;
    // The command number or the key; any value, negatives included (the own record's skills 0x72..0x77 give -5..0).
    int number = 0;
    // Whether the icon draws its number.
    bool numbered = false;
    // 0x5531d0's fill, 0 for none.
    float delay = 0.0f;
    // The own record's index, the list zone's index.
    int slot = 0;
    int column = 0;
    int row = 0;
};

struct BarView
{
    // 20
    bool dragons = false;
    // 23
    bool experienceShown = false;
    float experienceFraction = 0.0f;
    int experiencePhase = 0;
    // How much of the level is done, in whole hundredths: 100 with the next level's experience, or with more.
    int experiencePercent = 0;
    // The hero's, 0 before there is one.
    int level = 0;
    // The frame's GetTickCount, in ms: what the bar's documents move the gauges and tell the news by.
    std::uint32_t clock = 0;
    BarHelp experienceHelp;
    // The help's two numbers, with their commas; empty without the help.
    std::string experienceNow;
    std::string experienceNext;
    // 24
    int agHeight = 0;
    int ag = 0;
    int agMaximum = 1;
    BarHelp agHelp;
    // 29, before the friends' icons
    BarOrb life;
    BarOrb mana;
    bool poisoned = false;
    bool partyOpen = false;
    bool characterOpen = false;
    bool inventoryOpen = false;
    BarHelp partyHelp;
    BarHelp characterHelp;
    BarHelp inventoryHelp;
    // 29, after them
    bool commandsOpen = false;
    bool guildOpen = false;
    BarHelp commandsHelp;
    BarHelp guildHelp;
    // The first of the three lines of the original's help, the button's name; season1 does not draw it (P-C63).
    BarHelp friendsHelp;
    bool skillShown = false;
    BarSkill skill;
    bool skillListOpen = false;
    int skillListWidth = 0;
    std::vector<BarSkill> skillList;
    std::vector<BarSkill> ravenOrders;
    // Across, in the bar's units: the chat's window (where it opens, with the chat out of it), and what the open
    // windows leave of the world, from the screen's left edge to the first window or the screen's right edge. All four
    // follow the screen and the interface's size.
    int chatLeft = 186;
    int chatRight = 454;
    int worldLeft = 0;
    int worldRight = 640;
    // The chat's field, which stands over the bar's top.
    bool chatFieldOpen = false;
    int cellX = 0;
    int cellY = 0;
    int lifeNumber = 0;
    int manaNumber = 0;
    std::array<int, 3> quickSlotCounts{};
};

// The four points of the frame where the bar is drawn.
enum class BarLayer : std::uint8_t
{
    Fondo,     // 20: barra-fondo.rml
    Medidores, // 23 and 24: barra-medidores.rml
    Barra,     // 29 up to the friends' icons: barra.rml
    Frente,    // 29 after them: barra-frente.rml
};

// What the HUD asks of the bar's documents, which it cannot name (game/Gui is above it). ModuleStates carries a
// pointer to it; without one, no zone holds the mouse and the bar is not drawn.
struct BarPorts
{
    // Whether the mouse is in that zone of the bar now (index -1 for a zone without one).
    std::function<bool(std::string_view zone, int index)> inZone;
    // The zone's box in whole units on the Hud canvas, as the documents last laid it out; none if none shows it. The
    // quick slots' 3D potions stand on it.
    std::function<std::optional<Kernel::LayoutBox>(std::string_view zone, int index)> box{};
    // The layer's part of the view, at its point of the frame, where the documents draw it.
    std::function<void(BarLayer layer, const BarView& view)> show;
};

// The zones the HUD asks about, as the documents name them (mu-zone, contracts.md).
namespace BarZone
{
inline constexpr std::string_view Commands = "commands";
inline constexpr std::string_view CommandsHelp = "commandsHelp";
inline constexpr std::string_view Guild = "guild";
inline constexpr std::string_view Friends = "friends";
inline constexpr std::string_view Party = "party";
inline constexpr std::string_view Character = "character";
inline constexpr std::string_view Inventory = "inventory";
inline constexpr std::string_view Life = "life";
inline constexpr std::string_view Mana = "mana";
inline constexpr std::string_view Experience = "experience";
inline constexpr std::string_view Ag = "ag";
inline constexpr std::string_view Skill = "skill";
// What the tooltip of the hero's skill hangs from, for a document that puts its list over `skill`. It takes no mouse.
inline constexpr std::string_view SkillHelp = "skillHelp";
// Its index is the skill's slot.
inline constexpr std::string_view SkillList = "skillList";
// Its index is the order's column.
inline constexpr std::string_view RavenOrder = "ravenOrder";
inline constexpr std::string_view QuickSlot = "quickSlot";
} // namespace BarZone

// Whether the mouse is in that zone of the documents behind `ports` (that item of it, when `index` is 0 or more), as
// their last draw laid it out: the steps run before the draw. Without documents, in none.
[[nodiscard]] inline bool InBarZone(const BarPorts* ports, std::string_view zone, int index = -1)
{
    return ports != nullptr && ports->inZone && ports->inZone(zone, index);
}

// The box of that zone of the documents behind `ports` (that item of it, when `index` is 0 or more); none without
// documents, without the port or without the zone.
[[nodiscard]] inline std::optional<Kernel::LayoutBox> BarZoneBox(const BarPorts* ports, std::string_view zone,
                                                                 int index = -1)
{
    if (ports == nullptr || !ports->box)
        return std::nullopt;
    return ports->box(zone, index);
}
} // namespace Client::Hud
