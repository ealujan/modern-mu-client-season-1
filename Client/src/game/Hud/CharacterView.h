#pragma once

#include "Kernel/WindowLayouts.h"
#include "Ui/HelpView.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

// The character window as plain data (interface step 6): what its turn reads of the game, with its rand() and writes,
// for the window's document to show. Texts in UTF-8, as the game composes them; a colour is a kind.
namespace Client::Hud
{
// 0x6c8e5c by whether the items add something to the stat: base or sumado.
enum class StatKind : std::uint8_t
{
    Base,
    Added,
};

struct CharacterStat
{
    std::string text;
    StatKind kind{};
};

struct CharacterView
{
    // The name's colour as 0x555a70 takes it: 0 to 5, and 6 for any other (nivel-otro).
    std::uint8_t pkLevel = 0;
    std::string name;
    std::string className;
    std::string server;
    // 2 − a and a (0x5ee6a1), exact; the class's may pass 1 (Q-C677).
    float classAlpha = 1.0f;
    float serverAlpha = 1.0f;
    // Five stat rows and buttons, and the command.
    bool darkLord = false;
    std::string level;
    std::string experience;
    std::string pointsLine;
    std::string letters;
    // Strength, agility, vitality, energy and the Dark Lord's command.
    std::array<CharacterStat, 5> stats{};
    std::string damage;
    bool damageHighlighted = false;
    std::string defense;
    std::string speed;
    std::string life;
    std::string mana;
    // Classes 0 and 3; empty otherwise.
    std::string magic;
    std::string skillDamage;
    // Class 3's, one line lower (y + 0x15e).
    bool skillDamageLower = false;
    bool pointsShown = false;
    std::string points;
    // How many they are, for a skin that writes the number apart.
    std::int32_t pointsLeft = 0;
    // By stat: the mouse over its button with the left button down.
    std::array<bool, 5> pressed{};
    Ui::HelpView closeHelp;
};

// What the HUD asks of the character's document.
struct CharacterPorts
{
    // The document shown and drawn with `view` at the window's turn; the layout its zones give, none without them.
    std::function<std::optional<Kernel::CharacterLayout>(const CharacterView& view)> show;
};
} // namespace Client::Hud
