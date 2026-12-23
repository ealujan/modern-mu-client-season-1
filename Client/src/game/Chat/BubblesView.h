#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

// The chat bubbles as plain data (interface step 6, family 5): what the HUD's stage 12 (0x5a9050) leaves of each bubble
// it draws, after the measurement, the projection, the overlap and the edges. Texts in UTF-8
// (Core::DecodeWindows1252 of the bytes); a colour is a kind, not a value. Places are area pixels.
namespace Client::Chat
{
// The name, guild and post lines' text, by the speaker's +0x64 (0x556600..0x556650).
inline constexpr const char* NpcNameKind = "npc";
inline constexpr const char* HeroNameKind = "heroe";
inline constexpr const char* LesserHeroNameKind = "heroe-menor";
inline constexpr const char* CommonNameKind = "comun";
inline constexpr const char* PkWarningNameKind = "aviso-pk";
inline constexpr const char* MurdererNameKind = "asesino";
inline constexpr const char* GreaterMurdererNameKind = "asesino-mayor";
// The said lines' text: fading with fewer than 10 steps left.
inline constexpr const char* SaidLineKind = "linea";
inline constexpr const char* FadingLineKind = "apagada";
// The background of the name, guild and post lines and the prefix's colour, by the owner's +0x370 (0x513270,
// 0x5132a0): the hero's own, another of his guild or alliance, a rival one, and any other. Without a guild the hero's
// index and another's are both 0xffff, which the original takes as the same guild (06 § Texto): the last kind.
inline constexpr const char* OwnRelationKind = "propio";
inline constexpr const char* AllyRelationKind = "aliado";
inline constexpr const char* RivalRelationKind = "rival";
inline constexpr const char* NoRelationKind = "otro";
inline constexpr const char* BothGuildlessKind = "sin-gremio-ambos";
// The background of the said lines, by +0x65 (0x5569ec..0x556a1f).
inline constexpr const char* NoGuildKind = "sin-gremio";
inline constexpr const char* GuildKind = "gremio";
inline constexpr const char* OtherGuildKind = "otro-gremio";

// One line of a bubble (0x553e50), in 0x555b00's order.
struct BubbleLineView
{
    int top = 0;
    std::string text;
    int rows = 0;
    std::string textKind;
    std::string backgroundKind;
    // The first columns, in the prefix's colour: the whole guild or post; 0 in the other lines.
    int prefixColumns = 0;
    std::string prefixKind;
    bool clampY = false;
    // Under the mouse, this line's text and background colours swap (0x5567d1).
    bool swapped = false;
};

// 0x5563a4..0x5565ef: a shop owner's header, text 1104 and the short title in bold, in the sign's colours
// (Kernel::ShopSignColorsOfKind).
struct BubbleShopView
{
    int top = 0;
    std::string header;
    // What text 1104 takes of the bubble's width; the title takes the rest.
    int headerWidth = 0;
    std::string title;
    int rows = 0;
    std::string headerKind;
    std::string nameKind;
    bool chosen = false;
    bool clampY = false;
};

struct BubbleView
{
    int left = 0;
    int top = 0;
    // The box's columns, up to 1280.
    int width = 0;
    std::optional<BubbleShopView> shop;
    std::vector<BubbleLineView> lines;
    // The mouse is over it in the half of the blink that swaps the colours.
    bool hovered = false;
};

struct BubblesView
{
    // One per bubble drawn, in 0x5a9050's order.
    std::vector<BubbleView> bubbles;
};

// What the HUD asks of the bubbles' document, which it cannot name (game/Gui is above it). Empty, the ported drawing
// draws the view.
struct BubblePorts
{
    std::function<void(const BubblesView&)> show;
};
} // namespace Client::Chat
