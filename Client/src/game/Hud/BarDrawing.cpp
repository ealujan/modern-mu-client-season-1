#include "Hud/BarDrawing.h"

#include "Core/Windows1252BestFit.h"
#include "Hud/BarView.h"
#include "Math/X87.h"
#include "Render/OriginalQuad.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/HudPrimitives.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Hud
{
namespace
{
using Math::F32;
using Render::BlendMode;
using Render::Color;

constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};
// The unusable skill's tint (0x5a5860), and the color of the hero's skill (0x5a9f4e) and of its number (0x5a61ea).
constexpr Color SkillTint{1.0f, 0.5f, 0.5f, 1.0f};
constexpr Color SkillColor{1.0f, 0.9f, 0.8f, 1.0f};
// The list's and the raven's other skills (0x5aa2f0, 0x421b90).
constexpr Color Unselected{0.6f, 0.7f, 0.8f, 1.0f};
// 0x5531d0: the delay's half red.
constexpr Color DelayColor{1.0f, 0.5f, 0.5f, 0.5f};
// 0x5abcd0: the experience's fill and its phase.
constexpr Color ExperienceColor{0.92f, 0.8f, 0.34f, 1.0f};
constexpr Color PhaseColor{0.91f, 0.81f, 0.6f, 1.0f};
// The AG and the numbers of life, mana and the slots (0x5a8d2a, 0x5aa780), and the hero's cell.
constexpr Color NumberColor{1.0f, 0.95f, 0.75f, 1.0f};
constexpr Color CellColor{0.6f, 0.6f, 0.6f, 1.0f};

// 0x6b8940: the icons' texel.
constexpr double Texel = 0.00390625;
// The skill icons: 32 × 36 in their 8-column atlases.
constexpr int IconWidth = 32;
constexpr int IconHeight = 36;
constexpr int AtlasColumns = 8;
// Interface\Skill.jpg, Skill2.jpg and command.jpg.
constexpr std::uint16_t SkillAtlas = 0x12a;
constexpr std::uint16_t Skill2Atlas = 299;
constexpr std::uint16_t CommandAtlas = 300;

// 0x621b60(slot, x, y, w, h, u, v, du, dv, 1, 1, 0): scaled in size and position, without alpha.
void Quad(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float y, float width, float height, float u,
          float v, float du, float dv)
{
    sprites.Quad(Render::ScaledQuad(Render::TextureSlot{slot}, x, y, width, height, u, v, du, dv));
}

// 0x554340, with the view's UTF-8 given back as the game's Windows-1252 bytes (the inverse of the fills'
// Core::DecodeWindows1252). A text that is not UTF-8, which no fill makes, is not drawn.
void DrawTheHelp(Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text, int x, int y, const BarHelp& help)
{
    if (!help.shown)
        return;
    const std::optional<std::string> bytes = Core::EncodeWindows1252Xp(help.text);
    if (bytes)
        Ui::DrawHelp(sprites, text, x, y, *bytes);
}

// 0x5abe3b..0x5abfbd: the experience's fill, 198 wide at its fraction, and its phase.
void DrawTheExperience(const BarView& view, Render::SpriteBatch& sprites)
{
    if (!view.experienceShown)
        return;
    sprites.SetColor(ExperienceColor);
    sprites.ColorQuad(221.0f, 439.0f, F32(static_cast<double>(view.experienceFraction) * 198.0), 4.0f);
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(PhaseColor);
    Ui::DrawNumber(sprites, 425.0f, 434.0f, view.experiencePhase, 9.0f, 10.0f);
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
}

// 0x5a8d2a..0x5a8e33: the AG's fill from the bottom, with its v, and its number.
void DrawTheAg(const BarView& view, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    const auto fill = static_cast<float>(view.agHeight);
    sprites.SetColor(NumberColor);
    Quad(sprites, 0x101, 551.0f, F32(473.0 - static_cast<double>(fill)), 15.0f, fill, 0.0f, 0.0f, 0.9375f,
         F32(static_cast<double>(fill) * 0.015625));
    Ui::DrawNumber(sprites, 571.0f, 467.0f, view.ag, 9.0f, 10.0f);
}

// An orb: the slot at (x, 432 + missing · 48, 53, 48 − missing · 48 / 64), with v at missing · 48 / 64. The height
// subtracts the v and not the pixels, like the original (0x5a9840).
void DrawOrb(Render::SpriteBatch& sprites, std::uint16_t slot, float x, float missing)
{
    const double pixels = static_cast<double>(missing) * 48.0;
    const float v = F32(pixels * 0.015625);
    Quad(sprites, slot, x, F32(pixels + 432.0), 53.0f, F32(48.0 - static_cast<double>(v)), 0.0f, v, 0.828125f, 0.75f);
}

// The party, character and inventory buttons: their help and, open, their pressed look.
void DrawTheBarButtons(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    struct Button
    {
        int left = 0;
        std::uint16_t slot = 0;
        const BarHelp& help;
        bool open = false;
    };
    const std::array<Button, 3> buttons{{{348, 0xec, view.partyHelp, view.partyOpen},
                                         {379, 0xed, view.characterHelp, view.characterOpen},
                                         {410, 0xee, view.inventoryHelp, view.inventoryOpen}}};
    for (const Button& button : buttons)
    {
        DrawTheHelp(sprites, text, button.left, 437, button.help);
        if (button.open)
            Quad(sprites, button.slot, static_cast<float>(button.left), 452.0f, 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f);
    }
}

// 0x5a9de6: 0x40a5b0, the commands button; and the guild's.
void DrawTheCommandsAndGuildButtons(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    DrawTheHelp(sprites, text, 6, 420, view.commandsHelp);
    if (view.commandsOpen)
        Quad(sprites, 0x65c, 6.0f, 435.0f, 53.0f, 19.0f, 0.0f, 0.0f, 0.828125f, 0.59375f);
    DrawTheHelp(sprites, text, 582, 444, view.guildHelp);
    if (view.guildOpen)
        Quad(sprites, 0xfa, 582.0f, 459.0f, 52.0f, 18.0f, 0.0f, 0.0f, 0.8125f, 0.5625f);
}

std::uint16_t AtlasOf(std::string_view art)
{
    if (art == CommandArt)
        return CommandAtlas;
    return art == Skill2Art ? Skill2Atlas : SkillAtlas;
}

// Icon `cell` of its 8-column atlas (0x5a6140..0x5a61b4).
void DrawTheIcon(Render::SpriteBatch& sprites, const BarSkill& skill, int x, int y)
{
    Quad(sprites, AtlasOf(skill.art), static_cast<float>(x), static_cast<float>(y), static_cast<float>(IconWidth),
         static_cast<float>(IconHeight), F32(static_cast<double>((skill.cell % AtlasColumns) * IconWidth) * Texel),
         F32(static_cast<double>((skill.cell / AtlasColumns) * IconHeight) * Texel),
         F32(static_cast<double>(IconWidth) * Texel), F32((static_cast<double>(IconHeight) - 1.0) * Texel));
}

// 0x5531d0: the delay covers the icon from the bottom up with half red.
void DrawTheDelay(Render::SpriteBatch& sprites, float fill, int x, int y)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(DelayColor);
    sprites.ColorQuad(static_cast<float>(x),
                      F32(static_cast<double>(static_cast<float>(y)) +
                          static_cast<double>(static_cast<float>(IconHeight)) - static_cast<double>(fill)),
                      static_cast<float>(IconWidth), fill);
    sprites.SetBlend(BlendMode::Opaque);
}

// 0x5a5860: the icon, tinted red if it cannot be used, its delay and its number. The blend the number goes out with
// is the one 0x5a630b sets back after the delay; a command skill (0x5a61e7) keeps the one it found, which on the bar
// is that same one.
void DrawTheSkill(Render::SpriteBatch& sprites, const BarSkill& skill, int x, int y)
{
    sprites.SetColor(skill.chosen ? SkillColor : Unselected);
    if (skill.art.empty())
        return;
    if (skill.unusable)
        sprites.SetColor(SkillTint);
    DrawTheIcon(sprites, skill, x, y);
    if (skill.delay != 0.0f)
        DrawTheDelay(sprites, skill.delay, x, y);
    sprites.SetBlend(BlendMode::Alpha);
    if (skill.number == NoSkillNumber)
        return;
    sprites.SetColor(SkillColor);
    Ui::DrawNumber(sprites, F32(static_cast<double>(x) + 4.0), F32(static_cast<double>(y) + 26.0), skill.number, 9.0f,
                   10.0f);
}

// 0x5a9f9a..0x5aa356: the list's rows of 20 from (320 − width · 16, 370), the second 46 higher, and 0x421b90's raven
// orders from (256, 330).
void DrawTheSkillList(const BarView& view, Render::SpriteBatch& sprites)
{
    constexpr int ListTop = 370;
    constexpr int RowStep = 46;
    for (const BarSkill& skill : view.skillList)
        DrawTheSkill(sprites, skill, skill.column * IconWidth + 320 - view.skillListWidth * 16,
                     ListTop - skill.row * RowStep);
    for (const BarSkill& order : view.ravenOrders)
        DrawTheSkill(sprites, order, 256 + order.column * IconWidth, 330);
}

// The hero's cell, the life and the mana, and the quick slots' counts.
void DrawTheBarNumbers(const BarView& view, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(CellColor);
    Ui::DrawNumber(sprites, 24.0f, 462.0f, view.cellX, 8.0f, 9.0f);
    Ui::DrawNumber(sprites, 48.0f, 462.0f, view.cellY, 8.0f, 9.0f);
    sprites.SetColor(NumberColor);
    Ui::DrawNumber(sprites, 100.0f, 467.0f, view.lifeNumber, 9.0f, 10.0f);
    Ui::DrawNumber(sprites, 540.0f, 467.0f, view.manaNumber, 9.0f, 10.0f);
    for (std::size_t slot = 0; slot < view.quickSlotCounts.size(); ++slot)
    {
        if (view.quickSlotCounts[slot] > 0)
            Ui::DrawNumber(sprites, F32(static_cast<double>(slot) * 31.0 + 226.0), 447.0f, view.quickSlotCounts[slot],
                           9.0f, 10.0f);
    }
}
} // namespace

void DrawTheBottomBar(const BarView& view, Render::SpriteBatch& sprites)
{
    sprites.SetBlend(BlendMode::Alpha);
    if (view.dragons)
    {
        Quad(sprites, 0xe9, 0.0f, 387.0f, 108.0f, 45.0f, 0.0f, 0.0f, 0.84375f, 0.703125f);
        Quad(sprites, 0xe9, 532.0f, 387.0f, 108.0f, 45.0f, 0.84375f, 0.0f, -0.84375f, 0.703125f);
    }
    sprites.SetBlend(BlendMode::Opaque);
    Quad(sprites, 0xe6, 0.0f, 432.0f, 256.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f);
    Quad(sprites, 0xe7, 256.0f, 432.0f, 128.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f);
    Quad(sprites, 0xe8, 384.0f, 432.0f, 256.0f, 48.0f, 0.0f, 0.0f, 1.0f, 0.75f);
    sprites.SetBlend(BlendMode::Opaque);
}

void DrawTheMeters(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    DrawTheExperience(view, sprites);
    DrawTheHelp(sprites, text, 223, 424, view.experienceHelp);
    DrawTheAg(view, sprites);
    DrawTheHelp(sprites, text, 546, 419, view.agHelp);
}

void DrawTheBarUnderTheIcons(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    sprites.SetBlend(BlendMode::Alpha);
    sprites.SetColor(White);
    // 0x5a97fb: the green orb with poison (+0x78 & 1).
    DrawOrb(sprites, view.poisoned ? 0xf7 : 0xea, 97.0f, view.life.missing);
    DrawTheHelp(sprites, text, 103, 419, view.life.help);
    DrawOrb(sprites, 0xeb, 489.0f, view.mana.missing);
    DrawTheHelp(sprites, text, 495, 419, view.mana.help);
    DrawTheBarButtons(view, sprites, text);
}

void DrawTheBarOverTheIcons(const BarView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text)
{
    DrawTheCommandsAndGuildButtons(view, sprites, text);
    if (view.skillShown)
    {
        DrawTheSkill(sprites, view.skill, 304, 444);
        if (view.skillListOpen)
            DrawTheSkillList(view, sprites);
    }
    DrawTheBarNumbers(view, sprites);
}
} // namespace Client::Hud
