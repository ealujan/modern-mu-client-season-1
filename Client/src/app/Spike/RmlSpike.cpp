#include "Spike/RmlSpike.h"

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Platform/Sdl/Window.h"
#include "Render/CanvasTransform.h"
#include "Render/Gl/GlSpriteRenderer.h"
#include "Render/Gl/TextureTable.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Spike/MuImage.h"
#include "Spike/MuText.h"
#include "Spike/RmlGlRenderer.h"
#include "Ui/SpikeSwitch.h"

#include <RmlUi/Core.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::App::Spike
{
namespace
{
// RmlUi's clock: seconds since the spike started, from a steady clock.
class SpikeSystem final : public Rml::SystemInterface
{
public:
    double GetElapsedTime() override
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    }

    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override
    {
        std::fprintf(stderr, "[rmlui-spike] rml(%d): %s\n", static_cast<int>(type), message.c_str());
        return true;
    }

private:
    std::chrono::steady_clock::time_point m_start = std::chrono::steady_clock::now();
};

float F32(double value)
{
    return static_cast<float>(value);
}

// One digit of Ui::DrawNumber (0x6218f0): its left edge in reference units and its column in FontTest, in texels.
struct Digit
{
    Rml::String left;
    float u = 0.0f;
};

// An orb as 0x5a9840 draws it: the top, the height (which subtracts the v and not the pixels, like the original) and
// the texture's rect: always 48 rows (dv 0.75), from row v · 64, so the quad runs past the screen's bottom.
struct Orb
{
    Rml::String top;
    Rml::String height;
    Rml::String rect;
    bool shown = false;
};

// One of 0x621aa0's rectangles, in reference units, and its glColor.
struct RectView
{
    Rml::String left;
    Rml::String top;
    Rml::String width;
    Rml::String height;
    Rml::String color;
    Rml::String mode = "alpha";
};

// A help box as Ui::DrawHelp (0x554340) draws it: the frame's four black lines, the background at 0.8 and the text.
struct HelpView
{
    std::vector<RectView> rects;
    Rml::String x;
    Rml::String y;
    Rml::String text;
};

// What the bar's documents bind: Ui::SpikeBar's values in the shapes the documents draw.
struct BarView
{
    bool dragons = false;
    bool experience = false;
    Rml::String experienceWidth;
    std::vector<Digit> experienceDigits;
    int agHeight = 0;
    std::vector<Digit> agDigits;
    bool poisoned = false;
    Orb life;
    Orb mana;
    bool partyOpen = false;
    bool characterOpen = false;
    bool inventoryOpen = false;
    bool commandsOpen = false;
    bool guildOpen = false;
    std::vector<Digit> cellX;
    std::vector<Digit> cellY;
    std::vector<Digit> lifeDigits;
    std::vector<Digit> manaDigits;
    std::vector<Digit> quickDigits;
    // The helps of each layer that has them.
    std::vector<HelpView> helpsMiddle;
    std::vector<HelpView> helpsOver;
    std::vector<HelpView> helpsButtons;
};

// A float as the documents read it, every bit kept: RmlUi's own conversion prints three decimals, which moves the
// digits and the orbs a fraction of a unit away from the ported quads.
Rml::String Exact(float value, const char* unit = "")
{
    std::array<char, 48> text{};
    std::snprintf(text.data(), text.size(), "%.9g%s", static_cast<double>(value), unit);
    return Rml::String(text.data());
}

// FontTest's digits: 16 columns of 16 texels.
constexpr float DigitColumn = 16.0f;
// Ui::DrawNumber's advance, w · 0.7 as float.
constexpr float DigitAdvance = 0.7f;

// Ui::DrawNumber's places: the number centered on x (len · w · 0.5 to the left), each digit w · 0.7 after the last.
void AppendDigits(std::vector<Digit>& digits, float x, int number, float width)
{
    const std::string text = std::to_string(number);
    float at = F32(static_cast<double>(x) - static_cast<double>(text.size()) * static_cast<double>(width) * 0.5);
    const float advance = F32(static_cast<double>(width) * static_cast<double>(DigitAdvance));
    for (const char digit : text)
    {
        digits.push_back(Digit{.left = Exact(at, "dp"), .u = static_cast<float>(digit - '0') * DigitColumn});
        at = F32(static_cast<double>(advance) + static_cast<double>(at));
    }
}

std::vector<Digit> DigitsOf(float x, int number, float width)
{
    std::vector<Digit> digits;
    AppendDigits(digits, x, number, width);
    return digits;
}

// 0x5a9840's orb for `missing` (0 full, 1 empty): 48 rows of the 64 texture from missing · 48 · 64 / 64 down.
Orb OrbOf(float missing)
{
    if (std::isnan(missing))
        return Orb{};
    const double pixels = static_cast<double>(missing) * 48.0;
    const float v = F32(pixels * 0.015625);
    return Orb{.top = Exact(F32(pixels + 432.0), "dp"),
               .height = Exact(F32(48.0 - static_cast<double>(v)), "dp"),
               .rect = "0 " + Exact(v * 64.0f) + " 53 48",
               .shown = true};
}

// Ui::DrawHelp's numbers for a help at (x, y): the text measured in pixels and brought to reference units by the
// canvas's ratios, the frame 3 above and 2 left of the text, as the original's float math stores them.
HelpView HelpOf(const Ui::SpikeHelp& help, const SpikeText& text, Core::PixelSize area)
{
    const Render::Text::TextExtent extent = text.Measure(Render::Text::FontKind::Normal, help.text);
    const double textWidth = static_cast<double>(extent.width) / static_cast<double>(Render::RatioX(area));
    const double textHeight = static_cast<double>(extent.height) / static_cast<double>(Render::RatioY(area));
    const auto fx = static_cast<float>(help.x);
    const auto fy = static_cast<float>(help.y);
    const float top = F32(static_cast<double>(fy) - 3.0);
    const float left = F32(static_cast<double>(fx) - 2.0);
    const float frameWidth = F32(textWidth + 4.0);
    const float frameHeight = F32(textHeight + 4.0);
    const auto rect = [](float x, float y, float width, float height, const char* color)
    { return RectView{Exact(x, "dp"), Exact(y, "dp"), Exact(width, "dp"), Exact(height, "dp"), color, "alpha"}; };
    HelpView view;
    view.rects = {rect(left, top, frameWidth, 1.0f, "0 0 0 1"), rect(left, top, 1.0f, frameHeight, "0 0 0 1"),
                  rect(F32(textWidth + static_cast<double>(left) + 3.0), top, 1.0f, frameHeight, "0 0 0 1"),
                  rect(left, F32(textHeight + static_cast<double>(top) + 3.0), frameWidth, 1.0f, "0 0 0 1"),
                  rect(F32(static_cast<double>(fx) - 1.0), F32(static_cast<double>(fy) - 2.0), F32(textWidth + 2.0),
                       F32(textHeight + 2.0), "0 0 0 0.8")};
    view.x = std::to_string(help.x) + "dp";
    view.y = std::to_string(help.y) + "dp";
    view.text = help.text;
    return view;
}

BarView ViewOf(const Ui::SpikeBar& bar, const SpikeText& text, Core::PixelSize area)
{
    BarView view;
    view.dragons = bar.dragons;
    view.experience = bar.experience;
    view.experienceWidth = Exact(bar.experienceWidth, "dp");
    if (bar.experience)
        view.experienceDigits = DigitsOf(425.0f, bar.experienceDigit, 9.0f);
    view.agHeight = bar.agHeight;
    view.agDigits = DigitsOf(571.0f, bar.ag, 9.0f);
    view.poisoned = bar.poisoned;
    view.life = OrbOf(bar.missingLife);
    view.mana = OrbOf(bar.missingMana);
    view.partyOpen = bar.partyOpen;
    view.characterOpen = bar.characterOpen;
    view.inventoryOpen = bar.inventoryOpen;
    view.commandsOpen = bar.commandsOpen;
    view.guildOpen = bar.guildOpen;
    view.cellX = DigitsOf(24.0f, bar.cellX, 8.0f);
    view.cellY = DigitsOf(48.0f, bar.cellY, 8.0f);
    view.lifeDigits = DigitsOf(100.0f, bar.life, 9.0f);
    view.manaDigits = DigitsOf(540.0f, bar.mana, 9.0f);
    for (int slot = 0; slot < 3; ++slot)
    {
        if (bar.quickSlots[slot] > 0)
            AppendDigits(view.quickDigits, F32(static_cast<double>(slot) * 31.0 + 226.0), bar.quickSlots[slot], 9.0f);
    }
    for (const Ui::SpikeHelp& help : bar.helps)
    {
        std::vector<HelpView>* helps = help.layer == Ui::SpikeBarMiddle
                                           ? &view.helpsMiddle
                                           : (help.layer == Ui::SpikeBarOver ? &view.helpsOver : &view.helpsButtons);
        helps->push_back(HelpOf(help, text, area));
    }
    return view;
}

// "r g b" for a tint attribute, every bit kept.
Rml::String TintOf(const Ui::SpikeTint& tint)
{
    return Exact(tint.red) + " " + Exact(tint.green) + " " + Exact(tint.blue);
}

// One box of an item grid: its place from the window's corner and its picture.
struct CellView
{
    Rml::String left;
    Rml::String top;
    Rml::String src;
    Rml::String uv;
    Rml::String tint;
};

// What inventory.rml binds: Ui::SpikeInventory in the shapes the document draws.
struct InventoryView
{
    Rml::String x;
    Rml::String y;
    std::vector<Rml::String> equipment;
    bool helmet = true;
    std::vector<CellView> cells;
    Rml::String title;
    Rml::String zenLabel;
    Rml::String zenAmount;
    Rml::String zenColor;
    bool close = false;
    bool repair = false;
    bool shop = false;
    Rml::String repairSrc;
    Rml::String shopSrc;
    Rml::String setLabel;
    Rml::String setTint;
    std::vector<HelpView> helps;
};

InventoryView ViewOf(const Ui::SpikeInventory& inventory, const SpikeText& text, Core::PixelSize area)
{
    InventoryView view;
    view.x = std::to_string(inventory.x) + "dp";
    view.y = std::to_string(inventory.y) + "dp";
    for (const Ui::SpikeTint& tint : inventory.equipment)
        view.equipment.push_back(TintOf(tint));
    view.helmet = inventory.helmet;
    constexpr int Columns = 8;
    for (std::size_t i = 0; i < inventory.cells.size(); ++i)
    {
        const int column = static_cast<int>(i) % Columns;
        const int row = static_cast<int>(i) / Columns;
        const bool filled = inventory.filled[i];
        view.cells.push_back(CellView{.left = std::to_string(15 + column * 20) + "dp",
                                      .top = std::to_string(200 + row * 20) + "dp",
                                      .src = filled ? "slot:0x116:alpha" : "slot:0x115:alpha",
                                      .uv = filled ? "0 0 0.625 0.6666667" : "0 0 1 1",
                                      .tint = TintOf(inventory.cells[i])});
    }
    view.title = inventory.title;
    view.zenLabel = inventory.zenLabel;
    view.zenAmount = inventory.zenAmount;
    std::array<char, 16> color{};
    std::snprintf(color.data(), color.size(), "%08x", inventory.zenColor);
    view.zenColor = color.data();
    view.close = inventory.close;
    view.repair = inventory.repair;
    view.shop = inventory.shop;
    view.repairSrc = inventory.repairOn ? "slot:0x11f:alpha" : "slot:0x11e:alpha";
    view.shopSrc = inventory.shopOpen ? "slot:0x658:alpha" : "slot:0x657:alpha";
    view.setLabel = inventory.setLabel;
    view.setTint = TintOf(inventory.setColor) + " 1";
    for (const Ui::SpikeHelp& help : inventory.helps)
        view.helps.push_back(HelpOf(help, text, area));
    return view;
}

// One text of a window: what the document's line for it binds.
struct LineView
{
    bool shown = false;
    Rml::String text;
    Rml::String font = "normal";
    Rml::String color = "ffffffff";
    Rml::String background = "00000000";
    Rml::String tint = "1 1 1 1";
    Rml::String mode = "alpha";
};

Rml::String ModeOf(std::uint8_t blend);

Rml::String HexOf(std::uint32_t value)
{
    std::array<char, 16> text{};
    std::snprintf(text.data(), text.size(), "%08x", value);
    return text.data();
}

Rml::String FontName(std::uint8_t font)
{
    switch (static_cast<Render::Text::FontKind>(font))
    {
    case Render::Text::FontKind::Bold:
        return "bold";
    case Render::Text::FontKind::BigBold:
        return "bigbold";
    case Render::Text::FontKind::OtherFace12:
        return "other12";
    case Render::Text::FontKind::Credits:
        return "credits";
    case Render::Text::FontKind::Normal:
        break;
    }
    return "normal";
}

// The character window's lines, by the names its drawing records them with.
constexpr std::array<std::string_view, 20> CharacterFields{
    "name",         "class_line",       "server_line", "level",    "experience", "points", "strength", "damage",
    "agility",      "defense",          "speed",       "vitality", "life",       "energy", "mana",     "magic",
    "skill_damage", "skill_damage_low", "distribute",  "letters"};

// A button of the points to distribute: its top from the window's corner and its picture.
struct ButtonView
{
    Rml::String top;
    Rml::String src;
};

// What character.rml binds: Ui::SpikeCharacter in the shapes the document draws.
struct CharacterView
{
    Rml::String x;
    Rml::String y;
    bool lord = false;
    std::array<LineView, CharacterFields.size()> lines{};
    LineView command;
    std::vector<ButtonView> buttons;
    std::vector<HelpView> helps;
};

CharacterView ViewOf(const Ui::SpikeCharacter& character, const SpikeText& text, Core::PixelSize area)
{
    CharacterView view;
    view.x = std::to_string(character.x) + "dp";
    view.y = std::to_string(character.y) + "dp";
    view.lord = character.backs > 5;
    for (const Ui::SpikeLine& line : character.texts)
    {
        LineView* target = line.field == "command" ? &view.command : nullptr;
        for (std::size_t k = 0; k < CharacterFields.size() && target == nullptr; ++k)
        {
            if (CharacterFields[k] == line.field)
                target = &view.lines[k];
        }
        if (target == nullptr)
            continue;
        *target = LineView{.shown = true,
                           .text = line.text,
                           .font = FontName(line.font),
                           .color = HexOf(line.color),
                           .background = HexOf(line.background),
                           .tint = Exact(line.tint[0]) + " " + Exact(line.tint[1]) + " " + Exact(line.tint[2]) + " " +
                                   Exact(line.tint[3]),
                           .mode = ModeOf(line.blend)};
    }
    for (std::size_t i = 0; i < character.pressed.size(); ++i)
        view.buttons.push_back(ButtonView{.top = std::to_string(115 + 60 * static_cast<int>(i)) + "dp",
                                          .src = character.pressed[i] ? "slot:0x121:alpha" : "slot:0x120:alpha"});
    for (const Ui::SpikeHelp& help : character.helps)
        view.helps.push_back(HelpOf(help, text, area));
    return view;
}

// A picture of a recorded window: whether it was drawn, its texture with its blend, and its glColor.
struct QuadView
{
    bool shown = false;
    Rml::String src;
    Rml::String tint = "1 1 1 1";
};

// A recorded text at the place its code computed (Ui::SpikeLine's placement).
struct PlacedView
{
    Rml::String text;
    Rml::String font = "normal";
    Rml::String color = "ffffffff";
    Rml::String background = "00000000";
    Rml::String tint = "1 1 1 1";
    Rml::String mode = "alpha";
    Rml::String left = "0dp";
    Rml::String top = "0dp";
    Rml::String align;
    // The box in pixels a text centered in a box (Ui::SpikeInBox) takes, or empty.
    Rml::String box;
    // The width in pixels a clipped text (Ui::SpikeClipped) keeps, or empty.
    Rml::String clip;
};

// A piece of an ordered window (Ui::SpikePiece): a picture, a color box or a text, each with what its element reads.
struct PieceView
{
    bool isPicture = false;
    bool isBox = false;
    bool isText = false;
    Rml::String left = "0dp";
    Rml::String top = "0dp";
    Rml::String width = "0dp";
    Rml::String height = "0dp";
    Rml::String src;
    Rml::String uv;
    // A picture's shape (MuImage): empty, "pixels" or "rotated <degrees>".
    Rml::String shape;
    Rml::String tint = "1 1 1 1";
    Rml::String mode = "alpha";
    Rml::String text;
    Rml::String font = "normal";
    Rml::String color = "ffffffff";
    Rml::String background = "00000000";
    Rml::String align;
    Rml::String box;
    Rml::String clip;
    // An EDIT's text drawn by its columns at pixels (Ui::SpikeAtPixels): "x y first columns", or empty.
    Rml::String pixels;
    // A text cut at the left edge (Ui::SpikeClippedAtLeft): "1", or empty.
    Rml::String clipLeft;
    // A bubble's line (Ui::SpikeBoxed): "x y width rows prefixColumns prefixColor clampY", or empty.
    Rml::String boxed;
    // A text drawn by its columns (Ui::SpikeColumns): "first columns", or empty.
    Rml::String columns;
    // The canvas a front-end piece lies on (Ui::SpikePiece::canvas), or empty for the layer's.
    Rml::String canvas;
};

// What a recorded window's document binds (Ui::SpikeWindow): its corner, its texts and pictures by the names the
// document lists, its helps, its cells and the texts placed where their code computed.
struct WindowView
{
    Rml::String x = "0dp";
    Rml::String y = "0dp";
    std::vector<LineView> lines;
    std::vector<QuadView> quads;
    std::vector<HelpView> helps;
    std::vector<CellView> cells;
    std::vector<PlacedView> placed;
    std::vector<RectView> rects;
    std::vector<Rml::String> values;
    std::vector<PieceView> pieces;
};

Rml::String ModeOf(std::uint8_t blend)
{
    switch (static_cast<Render::BlendMode>(blend))
    {
    case Render::BlendMode::Additive:
        return "additive";
    case Render::BlendMode::Opaque:
        return "opaque";
    case Render::BlendMode::Alpha:
        break;
    }
    return "alpha";
}

Rml::String TintOf(const std::array<float, 4>& tint)
{
    return Exact(tint[0]) + " " + Exact(tint[1]) + " " + Exact(tint[2]) + " " + Exact(tint[3]);
}

void Fill(WindowView& view, const Ui::SpikeWindow& window, std::span<const std::string_view> lines,
          std::span<const std::string_view> quads, std::span<const std::string_view> values, const SpikeText& text,
          Core::PixelSize area)
{
    for (Rml::String& value : view.values)
        value = "0dp";
    for (const auto& [name, value] : window.values)
    {
        const auto at = std::ranges::find(values, std::string_view(name));
        if (at != values.end())
            view.values[static_cast<std::size_t>(at - values.begin())] = value;
    }
    view.x = std::to_string(window.x) + "dp";
    view.y = std::to_string(window.y) + "dp";
    for (LineView& line : view.lines)
        line = LineView{};
    for (QuadView& quad : view.quads)
        quad = QuadView{};
    view.placed.clear();
    for (const Ui::SpikeLine& line : window.texts)
    {
        const auto at = std::ranges::find(lines, std::string_view(line.field));
        if (at == lines.end())
        {
            if (line.placement != 0)
                view.placed.push_back(
                    PlacedView{.text = line.text,
                               .font = FontName(line.font),
                               .color = HexOf(line.color),
                               .background = HexOf(line.background),
                               .tint = TintOf(line.tint),
                               .mode = ModeOf(line.blend),
                               .left = std::to_string(line.x) + "dp",
                               .top = std::to_string(line.y) + "dp",
                               .align = line.placement == Ui::SpikeCentered ? "center" : "",
                               .box = line.placement == Ui::SpikeInBox ? std::to_string(line.box) : Rml::String(),
                               .clip = line.placement == Ui::SpikeClipped ? std::to_string(line.box) : Rml::String()});
            continue;
        }
        view.lines[static_cast<std::size_t>(at - lines.begin())] = LineView{.shown = true,
                                                                            .text = line.text,
                                                                            .font = FontName(line.font),
                                                                            .color = HexOf(line.color),
                                                                            .background = HexOf(line.background),
                                                                            .tint = TintOf(line.tint),
                                                                            .mode = ModeOf(line.blend)};
    }
    for (const Ui::SpikeQuad& quad : window.quads)
    {
        const auto at = std::ranges::find(quads, std::string_view(quad.field));
        if (at == quads.end())
            continue;
        std::array<char, 16> slot{};
        std::snprintf(slot.data(), slot.size(), "0x%x", static_cast<unsigned>(quad.slot));
        view.quads[static_cast<std::size_t>(at - quads.begin())] =
            QuadView{.shown = true,
                     .src = Rml::String("slot:") + slot.data() + ":" + ModeOf(quad.blend),
                     .tint = TintOf(quad.tint)};
    }
    view.helps.clear();
    for (const Ui::SpikeHelp& help : window.helps)
        view.helps.push_back(HelpOf(help, text, area));
    view.cells.clear();
    for (const Ui::SpikeCell& cell : window.cells)
        view.cells.push_back(CellView{.left = Exact(cell.left, "dp"),
                                      .top = Exact(cell.top, "dp"),
                                      .src = cell.filled ? "slot:0x116:alpha" : "slot:0x115:alpha",
                                      .uv = cell.filled ? "0 0 0.625 0.6666667" : "0 0 1 1",
                                      .tint = TintOf(cell.tint)});
    view.pieces.clear();
    for (const Ui::SpikePiece& piece : window.pieces)
    {
        PieceView& out = view.pieces.emplace_back();
        out.canvas = piece.canvas;
        if (piece.kind == Ui::SpikeTextPiece)
        {
            const Ui::SpikeLine& line = piece.line;
            out.isText = true;
            out.left = std::to_string(line.x) + "dp";
            out.top = std::to_string(line.y) + "dp";
            out.text = line.text;
            out.font = FontName(line.font);
            out.color = HexOf(line.color);
            out.background = HexOf(line.background);
            out.tint = TintOf(line.tint);
            out.mode = ModeOf(line.blend);
            out.align = line.placement == Ui::SpikeCentered ? "center" : "";
            out.box = line.placement == Ui::SpikeInBox ? std::to_string(line.box) : Rml::String();
            out.clip = line.placement == Ui::SpikeClipped ? std::to_string(line.box) : Rml::String();
            out.pixels = line.placement == Ui::SpikeAtPixels
                             ? std::to_string(line.x) + " " + std::to_string(line.y) + " " +
                                   std::to_string(line.first) + " " + std::to_string(line.box)
                             : Rml::String();
            out.boxed = line.placement == Ui::SpikeBoxed ? line.shape : Rml::String();
            out.columns = line.placement == Ui::SpikeColumns
                              ? std::to_string(line.first) + " " + std::to_string(line.box)
                              : Rml::String();
            out.clipLeft = line.placement == Ui::SpikeClippedAtLeft ? Rml::String("1") : Rml::String();
            if (line.placement == Ui::SpikeAtPixels || line.placement == Ui::SpikeBoxed)
            {
                out.left = "0dp";
                out.top = "0dp";
            }
            continue;
        }
        out.left = Exact(piece.rect.left, "dp");
        out.top = Exact(piece.rect.top, "dp");
        out.width = Exact(piece.rect.width, "dp");
        out.height = Exact(piece.rect.height, "dp");
        out.tint = TintOf(piece.rect.tint);
        out.mode = ModeOf(piece.rect.blend);
        if (piece.kind == Ui::SpikeBoxPiece)
        {
            out.isBox = true;
            continue;
        }
        out.isPicture = true;
        if (out.mode == "alpha" && !piece.rect.alphaTest)
            out.mode = "alpha-notest";
        if (piece.shape == Ui::SpikeShapeUiImage)
        {
            // Its place and size in its own space, and the rest of it in the shape (MuImage).
            const Render::UiImage& image = piece.image;
            std::array<char, 16> slot{};
            std::snprintf(slot.data(), slot.size(), "0x%x", image.slot ? static_cast<unsigned>(image.slot->value) : 0U);
            out.src = image.slot ? Rml::String("slot:") + slot.data() + ":" + out.mode : "color:" + out.mode;
            out.uv.clear();
            out.shape = "ui-image " + Exact(image.scaleX) + " " + Exact(image.scaleY) + " " +
                        Exact(image.textureWidth) + " " + Exact(image.textureHeight) + " " +
                        std::to_string(image.resizedWidth ? 1 : 0) + " " + std::to_string(image.resizedHeight ? 1 : 0) +
                        " " + std::to_string(image.frameTop.value_or(-1)) + " " + std::to_string(image.frameLeft) +
                        " " + std::to_string(image.uvHeight.value_or(-1));
            continue;
        }
        std::array<char, 16> slot{};
        std::snprintf(slot.data(), slot.size(), "0x%x", static_cast<unsigned>(piece.slot));
        out.src = Rml::String("slot:") + slot.data() + ":" + out.mode;
        out.uv = Exact(piece.uv[0]) + " " + Exact(piece.uv[1]) + " " + Exact(piece.uv[2]) + " " + Exact(piece.uv[3]);
        out.shape = piece.shape == Ui::SpikeShapePixels    ? Rml::String("pixels")
                    : piece.shape == Ui::SpikeShapeRotated ? "rotated " + Exact(piece.angle)
                                                           : Rml::String();
    }
    view.rects.clear();
    for (const Ui::SpikeRect& rect : window.rects)
        view.rects.push_back(RectView{.left = Exact(rect.left, "dp"),
                                      .top = Exact(rect.top, "dp"),
                                      .width = Exact(rect.width, "dp"),
                                      .height = Exact(rect.height, "dp"),
                                      .color = TintOf(rect.tint),
                                      .mode = ModeOf(rect.blend)});
}

// The commands window's (0x40a650) names.
constexpr std::array<std::string_view, 15> CommandsLines{"title",  "name1",  "name2",       "name3",      "name4",
                                                         "name5",  "name6",  "name7",       "name8",      "name9",
                                                         "name10", "name11", "chosen_name", "mouse_name", "notice"};
constexpr std::array<std::string_view, 24> CommandsQuads{
    "close",   "card",    "button1", "button2",  "button3",  "button4", "button5", "button6",
    "button7", "button8", "button9", "button10", "button11", "check1",  "check2",  "check3",
    "check4",  "check5",  "check6",  "check7",   "check8",   "check9",  "check10", "check11"};

// The party window's (0x5f0be0) names.
constexpr std::array<std::string_view, 33> PartyLines{
    "title",        "empty0",          "empty1",          "empty2",          "empty3",          "empty4",
    "empty5",       "empty6",          "member_name0",    "member_map0",     "member_cell0",    "member_numbers0",
    "kick_help0",   "member_name1",    "member_map1",     "member_cell1",    "member_numbers1", "kick_help1",
    "member_name2", "member_map2",     "member_cell2",    "member_numbers2", "kick_help2",      "member_name3",
    "member_map3",  "member_cell3",    "member_numbers3", "kick_help3",      "member_name4",    "member_map4",
    "member_cell4", "member_numbers4", "kick_help4"};
constexpr std::array<std::string_view, 11> PartyQuads{
    "close",         "kick0",         "kick1",         "kick2",         "kick3",        "kick4",
    "kick_pressed0", "kick_pressed1", "kick_pressed2", "kick_pressed3", "kick_pressed4"};
constexpr std::array<std::string_view, 5> PartyValues{"life0", "life1", "life2", "life3", "life4"};

// The guild window's (0x651c20) names, without its tabs (still ported).
constexpr std::array<std::string_view, 5> GuildLines{"title", "score", "no_guild0", "no_guild1", "no_guild2"};
constexpr std::array<std::string_view, 1> GuildQuads{"close"};

// The NPC shop's (0x5f4720) and the vault's (0x5f4e30) names.
constexpr std::array<std::string_view, 4> ShopLines{"title", "tax", "price_label", "price_amount"};
constexpr std::array<std::string_view, 6> ShopQuads{"buy", "sell", "repair", "repair_all", "repair_all_pressed",
                                                    "price_back"};
constexpr std::array<std::string_view, 5> VaultLines{"title", "zen_label", "zen_amount", "fee_label", "fee_amount"};
constexpr std::array<std::string_view, 8> VaultQuads{"zen_back", "button0",  "button1",  "button2",
                                                     "pressed0", "pressed1", "pressed2", "lock_keypad"};

// The trade window's (0x5f3b40) names.
constexpr std::array<std::string_view, 17> TradeLines{
    "title",     "other_guild", "other_name", "level_label",     "level",          "hero_name",
    "warning",   "line0",       "line1",      "line2",           "money_help",     "ok_help",
    "close_help", "other_zen_label", "other_zen_amount", "own_zen_label", "own_zen_amount"};
constexpr std::array<std::string_view, 10> TradeQuads{"line",          "other_mark", "other_ok", "money",
                                                      "money_pressed", "own_ok",     "close",    "other_zen_back",
                                                      "own_zen_back",  "arrow"};
constexpr std::array<std::string_view, 1> TradeValues{"arrow_top"};

// The chaos box's (0x5febf0) names: its lines by their top.
constexpr std::array<std::string_view, 12> ChaosLines{"title",   "title_plain", "tax",     "line50",
                                                      "line70",  "line90",      "line210", "line225",
                                                      "line240", "line255",     "line270", "potion_line"};
constexpr std::array<std::string_view, 2> ChaosQuads{"mix", "mix_pressed"};

// The Devil Square (0x5f5916) and Blood Castle (0x5f5e01) windows' names.
constexpr std::array<std::string_view, 13> DevilSquareLines{
    "title",        "button_text0", "button_text1", "button_text2", "button_text3", "button_text4", "button_text5",
    "story0",       "story1",       "story2",       "story3",       "story4",       "story5"};
constexpr std::array<std::string_view, 6> DevilSquareQuads{"button0", "button1", "button2",
                                                           "button3", "button4", "button5"};
constexpr std::array<std::string_view, 15> BloodCastleLines{
    "title",        "button_text0", "button_text1", "button_text2", "button_text3", "button_text4",
    "button_text5", "button_text6", "story0",       "story1",       "story2",       "story3",
    "story4",       "story5",       "story6"};
constexpr std::array<std::string_view, 7> BloodCastleQuads{"button0", "button1", "button2", "button3",
                                                           "button4", "button5", "button6"};

// The personal shop's (0x5f3030) names: its lines by their top.
constexpr std::array<std::string_view, 13> PersonalShopLines{
    "title",   "status",  "name",    "open_text", "close_text", "line230", "line245",
    "line260", "line275", "line290", "line305",   "line330",    "line345"};
constexpr std::array<std::string_view, 3> PersonalShopQuads{"name_back", "open_button", "close_button"};
constexpr std::array<std::string_view, 3> PersonalShopValues{"status_height", "status_color", "status_mode"};

// The pet trainer's (0x44b510) names, its three modes from the canvas's corner: lines by their top (x 0x13f) and the
// box's by theirs (x 0x163).
constexpr std::array<std::string_view, 15> TrainerLines{
    "title",     "line120",    "line140",    "line185",    "line215",     "line155",     "line180",    "line240",
    "box_title", "box_tax",    "box_line50", "box_line65", "box_line80",  "box_line215", "box_line230"};
constexpr std::array<std::string_view, 16> TrainerQuads{
    "tile0",     "tile1", "tile2", "tile3",       "tile4",     "rule_top", "rule_bottom", "button150",
    "button180", "button210", "close", "mix", "mix_pressed", "box_close", "bar0",        "bar1"};

// The quest window's (0x41ca20) names, its list and the NPC's dialog: the rows, answers and tab texts are placed texts.
constexpr std::array<std::string_view, 4> QuestLines{"title", "quest_name", "zen_label", "zen_amount"};
constexpr std::array<std::string_view, 17> QuestQuads{
    "line225", "list_line",   "frame_top",   "frame_bottom", "frame_left", "frame_right",
    "tab0",    "tab1",        "tab2",        "tab0_chosen",  "tab1_chosen", "tab2_chosen",
    "close",   "quest_button", "line325",    "finish",       "zen_back"};
constexpr std::array<std::string_view, 1> QuestValues{"quest_button_left"};

// The pet window's (0x424160) names beside the character window: the horse's and the raven's lines by their top.
constexpr std::array<std::string_view, 14> PetLines{
    "title",   "raven_name", "level",          "line120",       "line150",       "line165",       "line180",
    "line195", "line210",    "commands_title", "command_text0", "command_text1", "command_text2", "command_text3"};
constexpr std::array<std::string_view, 14> PetQuads{
    "pet_button", "tab0",        "tab1",        "tab0_chosen", "tab1_chosen", "line_top", "line_bottom",
    "close",      "stats_back0", "stats_back1", "command0",    "command1",    "command2", "command3"};
constexpr std::array<std::string_view, 1> PetValues{"pet_button_left"};

// The guild master's window's (0x654900) names: its four pages, the mark editor's squares by row and column (and the
// palette's by color), each with its frame.
constexpr std::array<std::string_view, 7> SecondGuildLines{"title", "question", "guild_line", "name_label", "editor_row1", "editor_row2", "confirm_name"};
constexpr std::array<std::string_view, 181> SecondGuildQuads{"create", "create_pressed", "mark", "mark_pressed", "back", "back_pressed", "next", "next_pressed", "close", "name_field", "grid0_0_frame", "grid0_0", "grid0_1_frame", "grid0_1", "grid0_2_frame", "grid0_2", "grid0_3_frame", "grid0_3", "grid0_4_frame", "grid0_4", "grid0_5_frame", "grid0_5", "grid0_6_frame", "grid0_6", "grid0_7_frame", "grid0_7", "grid1_0_frame", "grid1_0", "grid1_1_frame", "grid1_1", "grid1_2_frame", "grid1_2", "grid1_3_frame", "grid1_3", "grid1_4_frame", "grid1_4", "grid1_5_frame", "grid1_5", "grid1_6_frame", "grid1_6", "grid1_7_frame", "grid1_7", "grid2_0_frame", "grid2_0", "grid2_1_frame", "grid2_1", "grid2_2_frame", "grid2_2", "grid2_3_frame", "grid2_3", "grid2_4_frame", "grid2_4", "grid2_5_frame", "grid2_5", "grid2_6_frame", "grid2_6", "grid2_7_frame", "grid2_7", "grid3_0_frame", "grid3_0", "grid3_1_frame", "grid3_1", "grid3_2_frame", "grid3_2", "grid3_3_frame", "grid3_3", "grid3_4_frame", "grid3_4", "grid3_5_frame", "grid3_5", "grid3_6_frame", "grid3_6", "grid3_7_frame", "grid3_7", "grid4_0_frame", "grid4_0", "grid4_1_frame", "grid4_1", "grid4_2_frame", "grid4_2", "grid4_3_frame", "grid4_3", "grid4_4_frame", "grid4_4", "grid4_5_frame", "grid4_5", "grid4_6_frame", "grid4_6", "grid4_7_frame", "grid4_7", "grid5_0_frame", "grid5_0", "grid5_1_frame", "grid5_1", "grid5_2_frame", "grid5_2", "grid5_3_frame", "grid5_3", "grid5_4_frame", "grid5_4", "grid5_5_frame", "grid5_5", "grid5_6_frame", "grid5_6", "grid5_7_frame", "grid5_7", "grid6_0_frame", "grid6_0", "grid6_1_frame", "grid6_1", "grid6_2_frame", "grid6_2", "grid6_3_frame", "grid6_3", "grid6_4_frame", "grid6_4", "grid6_5_frame", "grid6_5", "grid6_6_frame", "grid6_6", "grid6_7_frame", "grid6_7", "grid7_0_frame", "grid7_0", "grid7_1_frame", "grid7_1", "grid7_2_frame", "grid7_2", "grid7_3_frame", "grid7_3", "grid7_4_frame", "grid7_4", "grid7_5_frame", "grid7_5", "grid7_6_frame", "grid7_6", "grid7_7_frame", "grid7_7", "palette0_frame", "palette0", "palette1_frame", "palette1", "palette2_frame", "palette2", "palette3_frame", "palette3", "palette4_frame", "palette4", "palette5_frame", "palette5", "palette6_frame", "palette6", "palette7_frame", "palette7", "palette8_frame", "palette8", "palette9_frame", "palette9", "palette10_frame", "palette10", "palette11_frame", "palette11", "palette12_frame", "palette12", "palette13_frame", "palette13", "palette14_frame", "palette14", "palette15_frame", "palette15", "chosen_frame", "chosen", "name_frame_top", "name_frame_bottom", "name_frame_left", "name_frame_right", "mark_frame_top", "mark_frame_bottom", "mark_frame_left", "mark_frame_right", "new_mark"};

// The event chip window's (0x5f6580) names: its buttons and lines by their top.
constexpr std::array<std::string_view, 7> EventChipLines{"title",    "label290", "label325", "count290",
                                                         "count300", "count325", "count335"};
constexpr std::array<std::string_view, 5> EventChipQuads{"button220", "button231", "serial_frame", "confirm_button",
                                                         "close"};

// The castle's Senior window's (0x6694c0) names: its tab labels and pictures; the other texts are placed.
constexpr std::array<std::string_view, 8> CastleSeniorLines{
    "tab_label0", "tab_label0_chosen", "tab_label1", "tab_label1_chosen",
    "tab_label2", "tab_label2_chosen", "tab_label3", "tab_label3_chosen"};
constexpr std::array<std::string_view, 50> CastleSeniorQuads{"tab0",
                                                             "tab0_chosen",
                                                             "tab1",
                                                             "tab1_chosen",
                                                             "tab2",
                                                             "tab2_chosen",
                                                             "tab3",
                                                             "tab3_chosen",
                                                             "tab3_tall",
                                                             "map",
                                                             "gate0",
                                                             "gate1",
                                                             "gate2",
                                                             "gate3",
                                                             "gate4",
                                                             "gate5",
                                                             "statue0",
                                                             "statue1",
                                                             "statue2",
                                                             "statue3",
                                                             "rule_gate",
                                                             "rule_statue",
                                                             "rule_tax",
                                                             "arrow0",
                                                             "arrow0_pressed",
                                                             "arrow1",
                                                             "arrow1_pressed",
                                                             "arrow2",
                                                             "arrow2_pressed",
                                                             "arrow3",
                                                             "arrow3_pressed",
                                                             "buy",
                                                             "buy_pressed",
                                                             "repair_gate",
                                                             "repair_gate_pressed",
                                                             "repair_statue",
                                                             "repair_statue_pressed",
                                                             "upgrade_life",
                                                             "upgrade_life_pressed",
                                                             "upgrade_defense",
                                                             "upgrade_defense_pressed",
                                                             "upgrade_recovery",
                                                             "upgrade_recovery_pressed",
                                                             "apply_tax",
                                                             "apply_tax_pressed",
                                                             "withdraw",
                                                             "withdraw_pressed",
                                                             "craft",
                                                             "craft_pressed",
                                                             "close"};

// The siege registration's (0x64d860) and the hunting zone's (0x64a060) names; their other texts are placed.
constexpr std::array<std::string_view, 6> CastleRegistrationLines{
    "tab_label0", "tab_label0_chosen", "tab_label1", "tab_label1_chosen", "tab_label2", "tab_label2_chosen"};
constexpr std::array<std::string_view, 13> CastleRegistrationQuads{"close",
                                                                   "tab0",
                                                                   "tab0_chosen",
                                                                   "tab1",
                                                                   "tab1_chosen",
                                                                   "tab2",
                                                                   "tab2_chosen",
                                                                   "register_guild",
                                                                   "register_guild_pressed",
                                                                   "register_marks",
                                                                   "register_marks_pressed",
                                                                   "give_up",
                                                                   "give_up_pressed"};
constexpr std::array<std::string_view, 16> CastleHuntQuads{
    "close",   "allowed",         "plus",       "plus_pressed",     "minus",    "minus_pressed",
    "commit",  "commit_pressed",  "enter329",   "enter329_pressed", "enter105", "enter105_pressed",
    "enter95", "enter95_pressed", "plus_arrow", "minus_arrow"};

// The siege weapon's (0x44ea60) and the gate lever's (0x44ff00) pictures; their texts are placed.
constexpr std::array<std::string_view, 10> SiegeWeaponQuads{"rule110", "rule290", "small0", "small1", "small2",
                                                            "wide0",   "wide1",   "big",    "action", "close"};
constexpr std::array<std::string_view, 6> SiegeGateQuads{"rule110", "rule290", "gate", "action", "action_lit", "close"};

// The pieces the spike can draw, each its own documents and data model.
enum class Piece : std::uint8_t
{
    Bar,
    Inventory,
    Character,
    Window,
};

// One RmlUi layer: its document, the piece it belongs to and the canvas it stands on. Layer n draws at marker n + 1.
struct LayerSpec
{
    std::string_view document;
    Piece piece;
    Render::Canvas canvas;
    // A recorded window's texts and pictures, by the names the document binds.
    std::span<const std::string_view> lines{};
    std::span<const std::string_view> quads{};
    std::span<const std::string_view> values{};
};

constexpr std::array<LayerSpec, 77> Layers{{
    {"bar-under", Piece::Bar, Render::Canvas::Center},
    {"bar-middle", Piece::Bar, Render::Canvas::Center},
    {"bar-over", Piece::Bar, Render::Canvas::Center},
    {"bar-buttons", Piece::Bar, Render::Canvas::Center},
    {"bar-numbers", Piece::Bar, Render::Canvas::Center},
    {"inventory", Piece::Inventory, Render::Canvas::Right},
    {"character", Piece::Character, Render::Canvas::Right},
    {"commands", Piece::Window, Render::Canvas::Right, CommandsLines, CommandsQuads},
    {"party", Piece::Window, Render::Canvas::Right, PartyLines, PartyQuads, PartyValues},
    {"guild", Piece::Window, Render::Canvas::Right, GuildLines, GuildQuads},
    {"shop", Piece::Window, Render::Canvas::Right, ShopLines, ShopQuads},
    {"vault", Piece::Window, Render::Canvas::Right, VaultLines, VaultQuads},
    {"trade", Piece::Window, Render::Canvas::Right, TradeLines, TradeQuads, TradeValues},
    {"chaos", Piece::Window, Render::Canvas::Right, ChaosLines, ChaosQuads},
    {"devil-square", Piece::Window, Render::Canvas::Right, DevilSquareLines, DevilSquareQuads},
    {"blood-castle", Piece::Window, Render::Canvas::Right, BloodCastleLines, BloodCastleQuads},
    {"personal-shop", Piece::Window, Render::Canvas::Right, PersonalShopLines, PersonalShopQuads, PersonalShopValues},
    {"trainer", Piece::Window, Render::Canvas::Right, TrainerLines, TrainerQuads},
    {"quest", Piece::Window, Render::Canvas::Right, QuestLines, QuestQuads, QuestValues},
    {"pet", Piece::Window, Render::Canvas::Right, PetLines, PetQuads, PetValues},
    {"second-guild", Piece::Window, Render::Canvas::Right, SecondGuildLines, SecondGuildQuads},
    {"event-chip", Piece::Window, Render::Canvas::Right, EventChipLines, EventChipQuads},
    {"castle-senior", Piece::Window, Render::Canvas::Right, CastleSeniorLines, CastleSeniorQuads},
    {"castle-registration", Piece::Window, Render::Canvas::Right, CastleRegistrationLines, CastleRegistrationQuads},
    {"castle-hunt", Piece::Window, Render::Canvas::Right, {}, CastleHuntQuads},
    {"siege-weapon", Piece::Window, Render::Canvas::Right, {}, SiegeWeaponQuads},
    {"siege-gate", Piece::Window, Render::Canvas::Right, {}, SiegeGateQuads},
    {"dialog", Piece::Window, Render::Canvas::Center},
    {"guild-tabs", Piece::Window, Render::Canvas::Right},
    {"party-list", Piece::Window, Render::Canvas::Right},
    {"messages", Piece::Window, Render::Canvas::Left},
    {"notices", Piece::Window, Render::Canvas::Center},
    {"chat-log", Piece::Window, Render::Canvas::Left},
    {"chat-input", Piece::Window, Render::Canvas::Center},
    {"world-labels", Piece::Window, Render::Canvas::Projected},
    {"hero-warnings", Piece::Window, Render::Canvas::Right},
    {"party-life", Piece::Window, Render::Canvas::Right},
    {"health-bars", Piece::Window, Render::Canvas::Projected},
    {"tooltips-left", Piece::Window, Render::Canvas::Left},
    {"tooltips-center", Piece::Window, Render::Canvas::Center},
    {"tooltips-right", Piece::Window, Render::Canvas::Right},
    {"old-windows", Piece::Window, Render::Canvas::Center},
    {"old-windows-2", Piece::Window, Render::Canvas::Center},
    {"old-windows-3", Piece::Window, Render::Canvas::Center},
    {"old-windows-4", Piece::Window, Render::Canvas::Center},
    {"cursor", Piece::Window, Render::Canvas::Projected},
    {"cursor-2", Piece::Window, Render::Canvas::Projected},
    {"grid-numbers", Piece::Window, Render::Canvas::Right},
    {"bar-skill", Piece::Window, Render::Canvas::Center},
    {"bar-friends", Piece::Window, Render::Canvas::Center},
    {"world-texts", Piece::Window, Render::Canvas::Projected},
    {"hover", Piece::Window, Render::Canvas::Projected},
    {"event-time", Piece::Window, Render::Canvas::Center},
    {"duel-request", Piece::Window, Render::Canvas::Center},
    {"overlays", Piece::Window, Render::Canvas::Center},
    {"move", Piece::Window, Render::Canvas::Left},
    {"set-label", Piece::Window, Render::Canvas::Center},
    {"war-score", Piece::Window, Render::Canvas::Center},
    {"switch-holders", Piece::Window, Render::Canvas::Left},
    {"status-icons", Piece::Window, Render::Canvas::Left},
    {"macro-time", Piece::Window, Render::Canvas::Center},
    {"event-countdown", Piece::Window, Render::Canvas::Left},
    {"castle-points", Piece::Window, Render::Canvas::Center},
    {"duel-score", Piece::Window, Render::Canvas::Center},
    {"slides", Piece::Window, Render::Canvas::Center},
    {"battle-clock", Piece::Window, Render::Canvas::Center},
    {"map-banner", Piece::Window, Render::Canvas::Center},
    {"siege-panel", Piece::Window, Render::Canvas::Right},
    {"battle-skill", Piece::Window, Render::Canvas::Center},
    {"crywolf", Piece::Window, Render::Canvas::Center},
    {"crywolf-contract", Piece::Window, Render::Canvas::Center},
    // The front end's stages: each piece names its own canvas.
    {"front-end", Piece::Window, Render::Canvas::Stretch},
    {"front-end-2", Piece::Window, Render::Canvas::Stretch},
    {"front-end-3", Piece::Window, Render::Canvas::Stretch},
    {"front-end-4", Piece::Window, Render::Canvas::Stretch},
    {"front-end-5", Piece::Window, Render::Canvas::Stretch},
    {"front-end-6", Piece::Window, Render::Canvas::Stretch},
}};
static_assert(Layers[Ui::SpikeFrontEndLayer - 1].document == "front-end", "the front end at its marker");
static_assert(Layers[Ui::SpikeFrontEndLayer + Ui::SpikeFrontEndLayers - 2].document == "front-end-6",
              "every front-end layer has its row");
static_assert(Layers[Ui::SpikeWarScoreLayer - 1].document == "war-score", "the war score at its marker");
static_assert(Layers[Ui::SpikeCrywolfContractLayer - 1].document == "crywolf-contract",
              "the last HUD step at its marker");
static_assert(Layers[Ui::SpikeWorldTextsLayer - 1].document == "world-texts", "the 3D texts at their marker");
static_assert(Layers[Ui::SpikeSetLabelLayer - 1].document == "set-label", "the set label at its marker");
static_assert(Layers[Ui::SpikeGridNumbersLayer - 1].document == "grid-numbers", "the grids' numbers at their marker");
static_assert(Layers[Ui::SpikeBarSkillLayer - 1].document == "bar-skill", "the bar's skill at its marker");
static_assert(Layers[Ui::SpikeBarFriendsLayer - 1].document == "bar-friends", "the bar's friends at their marker");
static_assert(Layers[Ui::SpikeCursorLayer - 1].document == "cursor", "the cursor draws at its marker");
static_assert(Layers[Ui::SpikeOldWindowsLayer - 1].document == "old-windows", "the old windows draw at their marker");
static_assert(Layers[Ui::SpikeOldWindowsLayer + Ui::SpikeOldWindowsLayers - 2].document == "old-windows-4",
              "every old windows layer has its row");
static_assert(Layers[Ui::SpikeTooltipsLeftLayer - 1].document == "tooltips-left", "the tooltips draw at their marker");
static_assert(Layers[Ui::SpikeTooltipsCenterLayer - 1].document == "tooltips-center",
              "the tooltips draw at their marker");
static_assert(Layers[Ui::SpikeTooltipsRightLayer - 1].document == "tooltips-right",
              "the tooltips draw at their marker");
static_assert(Layers[Ui::SpikePartyLifeLayer - 1].document == "party-life", "the party's bars draw at their marker");
static_assert(Layers[Ui::SpikeHealthBarsLayer - 1].document == "health-bars", "the health bars draw at their marker");
static_assert(Layers[Ui::SpikeHeroWarningsLayer - 1].document == "hero-warnings",
              "the hero's warnings draw at their marker");
static_assert(Layers[Ui::SpikeWorldLabelsLayer - 1].document == "world-labels",
              "the world labels draw at their marker");
static_assert(Layers[Ui::SpikeChatInputLayer - 1].document == "chat-input", "the chat field draws at its marker");
static_assert(Layers[Ui::SpikeChatLogLayer - 1].document == "chat-log", "the chat log draws at its marker");
static_assert(Layers[Ui::SpikeNoticesLayer - 1].document == "notices", "the notices draw at their marker");
static_assert(Layers[Ui::SpikeMessagesLayer - 1].document == "messages", "the messages draw at their marker");
static_assert(Layers[Ui::SpikePartyListLayer - 1].document == "party-list", "the party's list draws at its marker");
static_assert(Layers[Ui::SpikeGuildTabsLayer - 1].document == "guild-tabs", "the guild's tabs draw at their marker");
static_assert(Layers[Ui::SpikeDialogLayer - 1].document == "dialog", "the center dialogs draw at their marker");
static_assert(Layers[Ui::SpikeSiegeGateLayer - 1].document == "siege-gate", "the gate lever draws at its marker");
static_assert(Layers[Ui::SpikeSiegeWeaponLayer - 1].document == "siege-weapon", "the siege weapon draws at its marker");
static_assert(Layers[Ui::SpikeCastleHuntLayer - 1].document == "castle-hunt", "the hunting zone draws at its marker");
static_assert(Layers[Ui::SpikeCastleRegistrationLayer - 1].document == "castle-registration",
              "the siege registration draws at its marker");
static_assert(Layers[Ui::SpikeCastleSeniorLayer - 1].document == "castle-senior", "the Senior draws at its marker");
static_assert(Layers[Ui::SpikeEventChipLayer - 1].document == "event-chip", "the event chips draw at their marker");
static_assert(Layers[Ui::SpikeSecondGuildLayer - 1].document == "second-guild", "the guild master draws at its marker");
static_assert(Layers[Ui::SpikePetLayer - 1].document == "pet", "the pet window draws at its marker");
static_assert(Layers[Ui::SpikeQuestLayer - 1].document == "quest", "the quest window draws at its marker");
static_assert(Layers[Ui::SpikeTrainerLayer - 1].document == "trainer", "the trainer draws at its marker");
static_assert(Layers[Ui::SpikePersonalShopLayer - 1].document == "personal-shop", "the shop draws at its marker");
static_assert(Layers[Ui::SpikeBloodCastleLayer - 1].document == "blood-castle", "Blood Castle draws at its marker");
static_assert(Layers[Ui::SpikeChaosLayer - 1].document == "chaos", "the chaos box draws at its marker");
static_assert(Layers[Ui::SpikeTradeLayer - 1].document == "trade", "the trade draws at its marker");
static_assert(Layers[Ui::SpikeShopLayer - 1].document == "shop", "the shop draws at its marker");
static_assert(Layers[Ui::SpikeVaultLayer - 1].document == "vault", "the vault draws at its marker");
static_assert(Layers[Ui::SpikeGuildLayer - 1].document == "guild", "the guild draws at its marker");
static_assert(Layers[Ui::SpikePartyLayer - 1].document == "party", "the party draws at its marker");
static_assert(Layers[Ui::SpikeCommandsLayer - 1].document == "commands", "the commands draw at their marker");
static_assert(Layers[Ui::SpikeInventoryLayer - 1].piece == Piece::Inventory, "the inventory draws at its marker");
static_assert(Layers[Ui::SpikeCharacterLayer - 1].piece == Piece::Character, "the character draws at its marker");

// A layer's file and the name MURET_SPIKE_RMLUI gives it: its document's, without a "-2" to "-9" (the old windows'
// next layers load the same document).
std::string_view FileOf(std::string_view document)
{
    const std::size_t size = document.size();
    if (size > 2 && document[size - 2] == '-' && document[size - 1] >= '2' && document[size - 1] <= '9')
        return document.substr(0, size - 2);
    return document;
}

bool Wants(std::string_view list, std::string_view name)
{
    std::size_t start = 0;
    while (start <= list.size())
    {
        std::size_t end = list.find(',', start);
        if (end == std::string_view::npos)
            end = list.size();
        if (list.substr(start, end - start) == name)
            return true;
        start = end + 1;
    }
    return false;
}
} // namespace

struct RmlSpike::Impl
{
    Impl(Platform::Sdl::Window& windowOfTheGame, Render::Gl::TextureTable& textures,
         Render::Frame::RasterizerFactory fonts, Core::Log& logOfTheGame, std::filesystem::path assetsFolder)
        : window(windowOfTheGame), log(logOfTheGame), assets(std::move(assetsFolder)),
          renderer(windowOfTheGame.Gl(), textures), text(std::move(fonts), textures, logOfTheGame)
    {
        SetSpikeText(&text);
    }

    struct Layer
    {
        bool tried = false;
        Rml::Context* context = nullptr;
        Rml::ElementDocument* document = nullptr;
        Rml::DataModelHandle model;
    };

    Platform::Sdl::Window& window;
    Core::Log& log;
    std::filesystem::path assets;
    SpikeSystem system;
    RmlGlRenderer renderer;
    SpikeText text;
    bool initialised = false;
    bool barWanted = false;
    bool inventoryWanted = false;
    bool characterWanted = false;
    // The recorded windows wanted, by layer.
    std::array<bool, Layers.size()> windowWanted{};
    std::array<std::unique_ptr<WindowView>, Layers.size()> windows{};
    // The layers are made at their first marker, in the game scene, when the slots they name are uploaded.
    std::array<Layer, Layers.size()> layers{};
    BarView view;
    InventoryView inventory;
    CharacterView character;
    Core::PixelSize size{};
    Render::ScreenLayout layout = Render::ScreenLayout::For(Core::PixelSize{640, 480});
    int frames = 0;
    int layersDrawn = 0;
    double seconds = 0.0;

    ~Impl()
    {
        Render::Gl::SetSpriteMarkerHook({});
        SetSpikeText(nullptr);
        if (initialised)
            Rml::Shutdown();
    }

    [[nodiscard]] bool Wanted(std::size_t index) const
    {
        switch (Layers[index].piece)
        {
        case Piece::Bar:
            return barWanted;
        case Piece::Inventory:
            return inventoryWanted;
        case Piece::Character:
            return characterWanted;
        case Piece::Window:
            break;
        }
        return windowWanted[index];
    }

    static void RegisterHelps(Rml::DataModelConstructor& model)
    {
        if (Rml::StructHandle<RectView> rect = model.RegisterStruct<RectView>())
        {
            rect.RegisterMember("left", &RectView::left);
            rect.RegisterMember("top", &RectView::top);
            rect.RegisterMember("width", &RectView::width);
            rect.RegisterMember("height", &RectView::height);
            rect.RegisterMember("color", &RectView::color);
            rect.RegisterMember("mode", &RectView::mode);
        }
        model.RegisterArray<std::vector<RectView>>();
        if (Rml::StructHandle<HelpView> help = model.RegisterStruct<HelpView>())
        {
            help.RegisterMember("rects", &HelpView::rects);
            help.RegisterMember("x", &HelpView::x);
            help.RegisterMember("y", &HelpView::y);
            help.RegisterMember("text", &HelpView::text);
        }
        model.RegisterArray<std::vector<HelpView>>();
    }

    void BindTheBar(Rml::DataModelConstructor& model)
    {
        if (Rml::StructHandle<Digit> digit = model.RegisterStruct<Digit>())
        {
            digit.RegisterMember("left", &Digit::left);
            digit.RegisterMember("u", &Digit::u);
        }
        model.RegisterArray<std::vector<Digit>>();
        RegisterHelps(model);
        if (Rml::StructHandle<Orb> orb = model.RegisterStruct<Orb>())
        {
            orb.RegisterMember("top", &Orb::top);
            orb.RegisterMember("height", &Orb::height);
            orb.RegisterMember("rect", &Orb::rect);
            orb.RegisterMember("shown", &Orb::shown);
        }
        model.Bind("dragons", &view.dragons);
        model.Bind("experience", &view.experience);
        model.Bind("experience_width", &view.experienceWidth);
        model.Bind("experience_digits", &view.experienceDigits);
        model.Bind("ag_height", &view.agHeight);
        model.Bind("ag_digits", &view.agDigits);
        model.Bind("poisoned", &view.poisoned);
        model.Bind("life", &view.life);
        model.Bind("mana", &view.mana);
        model.Bind("party_open", &view.partyOpen);
        model.Bind("character_open", &view.characterOpen);
        model.Bind("inventory_open", &view.inventoryOpen);
        model.Bind("commands_open", &view.commandsOpen);
        model.Bind("guild_open", &view.guildOpen);
        model.Bind("cell_x", &view.cellX);
        model.Bind("cell_y", &view.cellY);
        model.Bind("life_digits", &view.lifeDigits);
        model.Bind("mana_digits", &view.manaDigits);
        model.Bind("quick_digits", &view.quickDigits);
        model.Bind("helps_middle", &view.helpsMiddle);
        model.Bind("helps_over", &view.helpsOver);
        model.Bind("helps_buttons", &view.helpsButtons);
    }

    static void RegisterCells(Rml::DataModelConstructor& model)
    {
        if (Rml::StructHandle<CellView> cell = model.RegisterStruct<CellView>())
        {
            cell.RegisterMember("left", &CellView::left);
            cell.RegisterMember("top", &CellView::top);
            cell.RegisterMember("src", &CellView::src);
            cell.RegisterMember("uv", &CellView::uv);
            cell.RegisterMember("tint", &CellView::tint);
        }
        model.RegisterArray<std::vector<CellView>>();
    }

    void BindTheInventory(Rml::DataModelConstructor& model)
    {
        RegisterHelps(model);
        model.RegisterArray<std::vector<Rml::String>>();
        RegisterCells(model);
        model.Bind("x", &inventory.x);
        model.Bind("y", &inventory.y);
        model.Bind("equipment", &inventory.equipment);
        model.Bind("helmet", &inventory.helmet);
        model.Bind("cells", &inventory.cells);
        model.Bind("title", &inventory.title);
        model.Bind("zen_label", &inventory.zenLabel);
        model.Bind("zen_amount", &inventory.zenAmount);
        model.Bind("zen_color", &inventory.zenColor);
        model.Bind("close", &inventory.close);
        model.Bind("repair", &inventory.repair);
        model.Bind("shop", &inventory.shop);
        model.Bind("repair_src", &inventory.repairSrc);
        model.Bind("shop_src", &inventory.shopSrc);
        model.Bind("set_label", &inventory.setLabel);
        model.Bind("set_tint", &inventory.setTint);
        model.Bind("helps", &inventory.helps);
    }

    void BindTheCharacter(Rml::DataModelConstructor& model)
    {
        RegisterHelps(model);
        if (Rml::StructHandle<LineView> line = model.RegisterStruct<LineView>())
        {
            line.RegisterMember("shown", &LineView::shown);
            line.RegisterMember("text", &LineView::text);
            line.RegisterMember("font", &LineView::font);
            line.RegisterMember("color", &LineView::color);
            line.RegisterMember("background", &LineView::background);
            line.RegisterMember("tint", &LineView::tint);
            line.RegisterMember("mode", &LineView::mode);
        }
        if (Rml::StructHandle<ButtonView> button = model.RegisterStruct<ButtonView>())
        {
            button.RegisterMember("top", &ButtonView::top);
            button.RegisterMember("src", &ButtonView::src);
        }
        model.RegisterArray<std::vector<ButtonView>>();
        model.Bind("x", &character.x);
        model.Bind("y", &character.y);
        model.Bind("lord", &character.lord);
        for (std::size_t k = 0; k < CharacterFields.size(); ++k)
            model.Bind(Rml::String(CharacterFields[k]), &character.lines[k]);
        model.Bind("command", &character.command);
        model.Bind("buttons", &character.buttons);
        model.Bind("helps", &character.helps);
    }

    static void RegisterLines(Rml::DataModelConstructor& model)
    {
        if (Rml::StructHandle<LineView> line = model.RegisterStruct<LineView>())
        {
            line.RegisterMember("shown", &LineView::shown);
            line.RegisterMember("text", &LineView::text);
            line.RegisterMember("font", &LineView::font);
            line.RegisterMember("color", &LineView::color);
            line.RegisterMember("background", &LineView::background);
            line.RegisterMember("tint", &LineView::tint);
            line.RegisterMember("mode", &LineView::mode);
        }
    }

    void BindTheWindow(Rml::DataModelConstructor& model, std::size_t index)
    {
        const LayerSpec& spec = Layers[index];
        windows[index] = std::make_unique<WindowView>();
        WindowView& recorded = *windows[index];
        recorded.lines.resize(spec.lines.size());
        recorded.quads.resize(spec.quads.size());
        recorded.values.assign(spec.values.size(), "0dp");
        RegisterHelps(model);
        RegisterLines(model);
        RegisterCells(model);
        if (Rml::StructHandle<PlacedView> placed = model.RegisterStruct<PlacedView>())
        {
            placed.RegisterMember("text", &PlacedView::text);
            placed.RegisterMember("font", &PlacedView::font);
            placed.RegisterMember("color", &PlacedView::color);
            placed.RegisterMember("background", &PlacedView::background);
            placed.RegisterMember("tint", &PlacedView::tint);
            placed.RegisterMember("mode", &PlacedView::mode);
            placed.RegisterMember("left", &PlacedView::left);
            placed.RegisterMember("top", &PlacedView::top);
            placed.RegisterMember("align", &PlacedView::align);
            placed.RegisterMember("box", &PlacedView::box);
            placed.RegisterMember("clip", &PlacedView::clip);
        }
        model.RegisterArray<std::vector<PlacedView>>();
        if (Rml::StructHandle<PieceView> piece = model.RegisterStruct<PieceView>())
        {
            piece.RegisterMember("is_picture", &PieceView::isPicture);
            piece.RegisterMember("is_box", &PieceView::isBox);
            piece.RegisterMember("is_text", &PieceView::isText);
            piece.RegisterMember("left", &PieceView::left);
            piece.RegisterMember("top", &PieceView::top);
            piece.RegisterMember("width", &PieceView::width);
            piece.RegisterMember("height", &PieceView::height);
            piece.RegisterMember("src", &PieceView::src);
            piece.RegisterMember("uv", &PieceView::uv);
            piece.RegisterMember("shape", &PieceView::shape);
            piece.RegisterMember("tint", &PieceView::tint);
            piece.RegisterMember("mode", &PieceView::mode);
            piece.RegisterMember("text", &PieceView::text);
            piece.RegisterMember("font", &PieceView::font);
            piece.RegisterMember("color", &PieceView::color);
            piece.RegisterMember("background", &PieceView::background);
            piece.RegisterMember("align", &PieceView::align);
            piece.RegisterMember("box", &PieceView::box);
            piece.RegisterMember("clip", &PieceView::clip);
            piece.RegisterMember("pixels", &PieceView::pixels);
            piece.RegisterMember("clip_left", &PieceView::clipLeft);
            piece.RegisterMember("boxed", &PieceView::boxed);
            piece.RegisterMember("columns", &PieceView::columns);
            piece.RegisterMember("canvas", &PieceView::canvas);
        }
        model.RegisterArray<std::vector<PieceView>>();
        if (Rml::StructHandle<QuadView> quad = model.RegisterStruct<QuadView>())
        {
            quad.RegisterMember("shown", &QuadView::shown);
            quad.RegisterMember("src", &QuadView::src);
            quad.RegisterMember("tint", &QuadView::tint);
        }
        model.Bind("x", &recorded.x);
        model.Bind("y", &recorded.y);
        for (std::size_t k = 0; k < spec.lines.size(); ++k)
            model.Bind(Rml::String(spec.lines[k]), &recorded.lines[k]);
        for (std::size_t k = 0; k < spec.quads.size(); ++k)
            model.Bind(Rml::String(spec.quads[k]), &recorded.quads[k]);
        model.Bind("helps", &recorded.helps);
        model.Bind("cells", &recorded.cells);
        model.Bind("placed", &recorded.placed);
        model.Bind("rects", &recorded.rects);
        model.Bind("pieces", &recorded.pieces);
        for (std::size_t k = 0; k < spec.values.size(); ++k)
            model.Bind(Rml::String(spec.values[k]), &recorded.values[k]);
    }

    bool MakeLayer(std::size_t index)
    {
        Layer& layer = layers[index];
        layer.tried = true;
        const LayerSpec& spec = Layers[index];
        const std::string name(spec.document);
        layer.context = Rml::CreateContext(name, Rml::Vector2i(1, 1));
        if (layer.context == nullptr)
        {
            log.Error("RmlUi spike: CreateContext {} failed", name);
            return false;
        }
        Rml::DataModelConstructor model = layer.context->CreateDataModel(
            spec.piece == Piece::Bar ? "bar" : (spec.piece == Piece::Window ? "window" : Rml::String(spec.document)));
        if (spec.piece == Piece::Bar)
            BindTheBar(model);
        else if (spec.piece == Piece::Inventory)
            BindTheInventory(model);
        else if (spec.piece == Piece::Character)
            BindTheCharacter(model);
        else
            BindTheWindow(model, index);
        layer.model = model.GetModelHandle();
        const std::string path = (assets / "identical" / (std::string(FileOf(spec.document)) + ".rml")).string();
        layer.document = layer.context->LoadDocument(path);
        if (layer.document == nullptr)
        {
            log.Error("RmlUi spike: cannot load {}", path);
            return false;
        }
        layer.document->Show();
        log.Info("RmlUi spike: loaded {}", path);
        size = {};
        return true;
    }

    // The window's size and the canvases the layers stand on: 1 dp is one reference unit of them.
    void Follow()
    {
        const Core::PixelSize now = window.PixelSize();
        if (now == size)
            return;
        size = now;
        layout = Render::ScreenLayout::For(now);
        const Render::CanvasTransform center = layout.Transform(Render::Canvas::Center);
        const float ratio = static_cast<float>(center.area.width) / 640.0f;
        text.Follow(now);
        for (std::size_t index = 0; index < layers.size(); ++index)
        {
            Layer& layer = layers[index];
            if (layer.document == nullptr)
                continue;
            const Render::CanvasTransform canvas = layout.Transform(Layers[index].canvas);
            layer.context->SetDimensions(Rml::Vector2i(now.width, now.height));
            layer.context->SetDensityIndependentPixelRatio(ratio);
            layer.document->SetProperty(Rml::PropertyId::Left,
                                        Rml::Property(static_cast<float>(canvas.offsetX), Rml::Unit::PX));
            layer.document->SetProperty(Rml::PropertyId::Top,
                                        Rml::Property(static_cast<float>(canvas.offsetY), Rml::Unit::PX));
        }
        log.Info("RmlUi spike: {}x{}, center canvas {}x{} at ({}, {}), 1 dp = {} px", now.width, now.height,
                 center.area.width, center.area.height, center.offsetX, center.offsetY, static_cast<double>(ratio));
    }

    // At SpriteBatch::Mark: the layer's document over what the 2D drew so far.
    void DrawLayer(std::uint8_t marker)
    {
        if (marker < 1 || marker > layers.size())
            return;
        const std::size_t index = marker - 1;
        const LayerSpec& spec = Layers[index];
        if (!Wanted(index))
            return;
        Layer& layer = layers[index];
        const auto start = std::chrono::steady_clock::now();
        // The view first, so the document finds its values when it loads.
        text.Follow(window.PixelSize());
        const Render::CanvasTransform canvas = Render::ScreenLayout::For(window.PixelSize()).Transform(spec.canvas);
        SetMuCanvas(canvas);
        if (spec.piece == Piece::Bar)
            view = ViewOf(Ui::SpikeBarNow(), text, canvas.area);
        else if (spec.piece == Piece::Inventory)
            inventory = ViewOf(Ui::SpikeInventoryNow(), text, canvas.area);
        else if (spec.piece == Piece::Character)
            character = ViewOf(Ui::SpikeCharacterNow(), text, canvas.area);
        if (!layer.tried && !MakeLayer(index))
            return;
        if (layer.document == nullptr)
            return;
        if (windows[index])
            Fill(*windows[index], Ui::SpikeWindowNow(marker), spec.lines, spec.quads, spec.values, text, canvas.area);
        Follow();
        layer.model.DirtyAllVariables();
        layer.context->Update();
        renderer.BeginFrame(size.width, size.height);
        layer.context->Render();
        renderer.EndFrame();
        ++layersDrawn;
        seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    }
};

RmlSpike::RmlSpike(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

RmlSpike::~RmlSpike() = default;

std::unique_ptr<RmlSpike> RmlSpike::FromEnvironment(Platform::Sdl::Window& window, Render::Gl::TextureTable& textures,
                                                    Render::Frame::RasterizerFactory fonts,
                                                    const std::filesystem::path& assets, Core::Log& log)
{
    const char* value = std::getenv("MURET_SPIKE_RMLUI");
    if (value == nullptr)
        return nullptr;
    auto impl = std::make_unique<Impl>(window, textures, std::move(fonts), log, assets);
    if (!impl->renderer.Ready())
    {
        log.Error("RmlUi spike: {}", impl->renderer.Error());
        return nullptr;
    }
    Rml::SetSystemInterface(&impl->system);
    Rml::SetRenderInterface(&impl->renderer);
    if (!Rml::Initialise())
    {
        log.Error("RmlUi spike: Rml::Initialise failed");
        return nullptr;
    }
    impl->initialised = true;
    RegisterMuImage();
    RegisterMuText();
    impl->barWanted = Wants(value, "bar");
    impl->inventoryWanted = Wants(value, "inventory");
    impl->characterWanted = Wants(value, "character");
    for (std::size_t index = 0; index < Layers.size(); ++index)
        impl->windowWanted[index] =
            Layers[index].piece == Piece::Window && Wants(value, FileOf(Layers[index].document));
    Impl* drawing = impl.get();
    Render::Gl::SetSpriteMarkerHook([drawing](std::uint8_t marker) { drawing->DrawLayer(marker); });
    log.Info("RmlUi spike: identical pieces '{}' (bar {}, inventory {})", value, impl->barWanted,
             impl->inventoryWanted);
    return std::unique_ptr<RmlSpike>(new RmlSpike(std::move(impl)));
}

void RmlSpike::EndFrame()
{
    Impl& spike = *m_impl;
    constexpr int StatsEvery = 240;
    if (spike.layersDrawn == 0)
        return;
    if (++spike.frames % StatsEvery != 0)
        return;
    const RmlGlRenderer::DrawCounts counts = spike.renderer.TakeDrawCounts();
    spike.log.Info(
        "RmlUi spike: {} frames, {:.3f} ms of RmlUi (update and render, CPU side) and {:.1f} draws per frame",
        spike.frames, spike.seconds * 1000.0 / StatsEvery, static_cast<double>(counts.calls) / StatsEvery);
    spike.seconds = 0.0;
}
} // namespace Client::App::Spike
