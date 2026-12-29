#pragma once

#include "Render/SpriteVertex.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

// The HUD's notices as plain data (interface step 6, family 5): what the HUD's stages 6 to 10 (the status icons, the
// hero's warnings and the macro time) read of the game, in their order and with their rand() and writes, for their
// documents to show. Texts in UTF-8, as the game composes them (Core::DecodeWindows1252 of the bytes); what picks a
// colour or a texture is a kind, not a value.
namespace Client::Hud
{
// The atlases of the status icons (0x5a63d0): Interface\Skill.jpg, Skill2.jpg, command.jpg and StatusIcon.jpg.
inline constexpr const char* SkillAtlas = "habilidad";
inline constexpr const char* Skill2Atlas = "habilidad2";
inline constexpr const char* CommandAtlas = "comando";
inline constexpr const char* StatusAtlas = "estado";

// The kinds of a durability warning (0x5aac20), by what is left of the largest durability: nothing, up to 20 %, 30 %
// and 50 %.
inline constexpr const char* BrokenWarning = "rota";
inline constexpr const char* NearlyBrokenWarning = "casi-rota";
inline constexpr const char* VeryWornWarning = "muy-gastada";
inline constexpr const char* WornWarning = "gastada";

struct StatusIconView
{
    int left = 0;
    std::string atlas;
    // In the atlas's 8 columns.
    int cell = 0;
    // With the mouse over it, its help is shown.
    bool hovered = false;
};

// The hovered icon's help box, whose lines are in the HUD's tooltip.
struct StatusHelpView
{
    int x = 0;
    int y = 0;
    int lines = 0;
};

// The colours a text takes from what was drawn before it, 0xAABBGGRR.
struct InheritedColours
{
    std::uint32_t text = 0;
    std::uint32_t background = 0;
};

// The count of the arrows or of the bolts.
struct AmmoView
{
    int left = 0;
    int top = 0;
    std::string text;
};

// The helper's or the summon's name, which ends at `end`, and its gauge.
struct PetGaugeView
{
    bool shown = false;
    int end = 0;
    int top = 0;
    std::string text;
    float gaugeLeft = 0.0f;
    float gaugeTop = 0.0f;
    // Out of 50.
    int fill = 0;
};

struct DurabilityRowView
{
    int top = 0;
    std::string text;
    std::string kind;
};

struct DurabilityView
{
    // Not with the trade open.
    bool shown = false;
    // Where the rows' texts end. MuRet's: with the trade open too, for the other warnings.
    int left = 0;
    std::vector<DurabilityRowView> rows;
};

// The macro brake's "Macro Time" and its bar (0x5a736b).
struct MacroView
{
    bool shown = false;
    float left = 0.0f;
    // Out of 50.
    int fill = 0;
    InheritedColours colours;
};

struct HeroNoticesView
{
    // The color that the layer's texts are drawn in: the one the piece before it left.
    Render::Color ink{};
    std::vector<StatusIconView> icons;
    std::optional<StatusHelpView> help;
    std::vector<AmmoView> ammo;
    PetGaugeView helper;
    PetGaugeView summon;
    DurabilityView durability;
    // The colours of the ammo's, the helper's and the summon's texts.
    InheritedColours colours;
    MacroView macro;
};

// The documents, each shown at its stage: the status icons (6), the warnings (7 to 9) and the macro time (10).
enum class HeroNoticeLayer : std::uint8_t
{
    Icons,
    Warnings,
    Macro,
};

// A status icon's box in the reference units of its canvas, as its document laid it out.
struct StatusIconBox
{
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

// What the HUD asks of the notices' documents, which it cannot name (game/Gui is above it). ModuleStates carries a
// pointer to it; without one, nothing is drawn.
struct HeroNoticesPorts
{
    // The view as filled up to the layer's stage, at the point where that stage draws.
    std::function<void(HeroNoticeLayer, const HeroNoticesView&)> show;
    // The box of the icon in `slot` (0 to 7), where the last frame's document put it; none before its first layout,
    // and the hover then asks the original's rectangle.
    std::function<std::optional<StatusIconBox>(int slot)> iconBox;
};
} // namespace Client::Hud
