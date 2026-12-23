#include "Hud/Dialogs/GameDialogDrawing.h"

#include "Hud/Dialogs/DialogViewDrawing.h"
#include "Hud/Dialogs/GameDialogFill.h"
#include "Ui/DialogView.h"

#include "Ui/GameWindowDrawing.h"
#include "Kernel/ActorSearch.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Items/ItemsState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Chat/ChatBubbles.h"
#include "Events/EventDrawing.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Ui/GameHudContext.h"
#include "Render/Frame/ITextDrawer.h"
#include "ChaosMix/JewelBundleList.h"
#include "ChaosMix/ChaosMixState.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Ui/GameText.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindowDrawParts.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Hud/ModuleStates.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Hud::Dialogs
{
namespace
{
using Items::NoDialogItem;
using Render::BlendMode;
using Render::Color;

// 0x62db60's glColor3f: white.
constexpr Color White{1.0f, 1.0f, 1.0f, 1.0f};

// 0x62dba1 and 0x62db9b: the text colors (0x6c8e5c at −1 and 0x6c8e64 at 0).
constexpr Render::Text::TextColors DialogTextColors{.text = Render::PackedColor{0xffffffffu}};

// 0x61ccb0's slots: Message_box (0xf0), Message_box1 (0xfb) and Message_box2 (0xfc).
constexpr std::uint16_t MessageBoxSlot = 0xf0;
constexpr std::uint16_t BoxRowSlot = 0xfb;
constexpr std::uint16_t BoxEdgeSlot = 0xfc;

// Half of 640: 0x554180's centered texts (0x140 − (cx · 640 / W) / 2).
constexpr int CenterX = 0x140;

// 0x6310da..0x631202: the boxes' frame, 0xfc of 213 × 5, rows of 0xfb of 213 × 40 and 0xfc again, with the UVs
// (0, 0, 0.83203125, 0.625). The chaos box's and the jewel mix's use it.
constexpr float MessageBoxDu = 0.83203125f;
constexpr float BoxLeft = 213.0f;
constexpr float BoxWidth = 213.0f;
constexpr float BoxEdgeHeight = 5.0f;
constexpr float BoxRowHeight = 40.0f;
constexpr int BoxRowStep = 40;
constexpr float BoxDv = 0.625f;

// 0x62e65c..0x62e929: the chaos box mode (0x8e). The frame, 0xfc of 213 × 5 at (213, 120), 5 rows of 0xfb of 213 × 40
// from y = 125 and 0xfc again; the two buttons, 0xf0 of 150 × 35 at (245, 190 + 85i) with the UVs (0, 0, 0.83203125,
// 1), white with the mouse in [245, 395] × [y, y + 35] (edges included) and 0.7 otherwise; their title (735 + i) in
// bold, centered at y + 12, with 0xfffff0c8; and in the normal font, in white, each one's explanation at x = 0xf8
// (872, 873 and 1923 at y = 150, 160 and 170; 870 and 871 at 240 and 250).
constexpr int MixModeTop = 120;
constexpr int MixModeRows = 5;
constexpr int MixModeButtons = 2;
constexpr int MixModeButtonLeft = 245;
constexpr int MixModeButtonRight = 395;
constexpr int MixModeButtonTop = 190;
constexpr int MixModeButtonStep = 85;
constexpr float MixModeButtonWidth = 150.0f;
constexpr int MixModeButtonHeight = 35;
constexpr int MixModeTitleDrop = 12;
constexpr Color MixModeIdle{0.7f, 0.7f, 0.7f, 1.0f};
constexpr Render::PackedColor MixModeTitleColor{0xfffff0c8u};
constexpr std::size_t FirstMixModeTitle = 735;
constexpr int MixModeNotesX = 0xf8;
struct MixModeNote
{
    int y = 0;
    std::size_t text = 0;
};
constexpr std::array<MixModeNote, 3> RegularMixNotes{{{0x96, 872}, {0xa0, 873}, {0xaa, 1923}}};
constexpr std::array<MixModeNote, 2> ChaosWeaponNotes{{{0xf0, 870}, {0xfa, 871}}};
// 0x632323..0x63236d: the title, 734 in bold with 0xff0080ff, centered at y = 120 + 0xf.
constexpr std::size_t MixModeTitle = 734;
constexpr Render::PackedColor MixModeHeadColor{0xff0080ffu};
constexpr int MixModeTitleY = MixModeTop + 0xf;
// 0x62db60's tail (0x632323, 0x632372, ..) has the titles of the CL9.3 dialogs; those not from this phase stop in
// their drawing.
constexpr std::int32_t ChaosMixModeDialog = 0x8e;

// The jewel mix (CL9 milestone 6, phase 4a): the menu (0xa1, 0x62e92e..0x62ed05), the jewel and the bundle (0xa2,
// 0x62ed0a..0x62f36c), unmix (0xa4, 0x62f371..0x62fae6), the BC wait (0xa5, 0x62faeb..0x62fc1a) and the result (0xa6,
// 0x62fc1f..0x62febe). All with [EBP − 0x20] at 0x78: the frame from y = 120, like 0x8e.
constexpr std::int32_t JewelMenuDialog = 0xa1;
constexpr std::int32_t JewelChoiceDialog = 0xa2;
constexpr std::int32_t JewelUnmixDialog = 0xa4;
constexpr std::int32_t JewelWaitDialog = 0xa5;
constexpr std::int32_t JewelResultDialog = 0xa6;
constexpr int JewelMenuRows = 6;
constexpr int JewelChoiceRows = 7;
constexpr int JewelUnmixShortRows = 3;
constexpr int JewelUnmixRows = 7;
constexpr int JewelNoteRows = 2;
// The buttons' colors: hovered, white; otherwise 0.7 (0.8 in 0xa1's cancel and in 0xa6's OK); the chosen jewel,
// (1; 1; 0.2), and unchosen, 0.5.
constexpr Color JewelIdle = MixModeIdle;
constexpr Color JewelLightIdle{0.8f, 0.8f, 0.8f, 1.0f};
constexpr Color JewelChosen{1.0f, 1.0f, 0.2f, 1.0f};
constexpr Color JewelDisabled{0.5f, 0.5f, 0.5f, 1.0f};
constexpr Render::PackedColor JewelButtonTextColor = MixModeTitleColor;
constexpr int JewelCancelCenterX = 0x13f;
constexpr std::size_t JewelCancelText = Tables::Texts::CloseText;
constexpr float JewelButtonHeight = 25.0f;
// 0x62ea12..0x62ebd1: 0xa1's two buttons, 150 × 35 at x = 245, from y = 190 every 65; 1801 (mix) and 1800 (unmix) at
// y + 12; and before the first, 1802 and 1803 at x = 0xf8.
constexpr std::size_t MixText = Tables::Texts::MixJewelText;
constexpr std::size_t UnmixText = Tables::Texts::UnmixJewelText;
constexpr float JewelMenuButtonTop = 190.0f;
constexpr float JewelMenuButtonStep = 65.0f;
constexpr float JewelMenuTextDrop = 12.0f;
constexpr int JewelMenuNotesX = 0xf8;
constexpr std::array<MixModeNote, 2> JewelMenuNotes{{{0x96, 1802}, {0xa0, 1803}}};
// 0x62ebd7..0x62ecf2: 0xa1's cancel, 81 × 25 at (279, 320), its text at y = 0x148.
constexpr int JewelCancelLeft = 279;
constexpr int JewelCancelRight = 360;
constexpr float JewelCancelWidth = 81.0f;
constexpr int JewelMenuCancelTop = 320;
constexpr int JewelMenuCancelTextY = 0x148;
// 0x62edee..0x62f08f: 0xa2's two jewels (1806 and 1807), 80 × 25 at x = 235 + ftol(90 · k), y = 185, with the text
// centered at ftol(x + 275) and at y + 8; before them, 1804 and 1805 at x = 0xee. The step chooses from 245 + 80 · k
// (07 Q-C951).
constexpr float JewelChoiceTop = 185.0f;
constexpr float JewelKindStep = 90.0f;
constexpr int JewelKindLeft = 235;
constexpr float JewelKindWidth = 80.0f;
constexpr int JewelKindCenter = 275;
constexpr float JewelKindTextDrop = 8.0f;
constexpr std::size_t FirstJewelKindText = Tables::Texts::JewelOfBlessText;
constexpr int JewelChoiceNotesX = 0xee;
constexpr std::array<MixModeNote, 2> JewelChoiceNotes{{{0x9b, 1804}, {0xa5, 1805}}};
constexpr float JewelKindRowStep = 40.0f;
// 0x62f0bd..0x62f271: the three bundles, 170 × 35 at x = 235 every 45, with 1808 written with 10 · i jewels and
// 500000 · i zen into a 0x800-byte buffer, centered at y + 12.
constexpr int JewelBundles = 3;
constexpr int JewelBundleLeft = 235;
constexpr int JewelBundleRight = 405;
constexpr float JewelBundleWidth = 170.0f;
constexpr float JewelBundleHeight = 35.0f;
constexpr float JewelBundleStep = 45.0f;
constexpr std::size_t JewelBundleText = 1808;
constexpr std::int32_t JewelsPerBundle = 10;
constexpr std::int32_t ZenPerBundle = 500000;
constexpr std::size_t JewelBundleRoom = 0x800;
// 0x62f27e..0x62f36c: 0xa2's cancel at (279, 365), its text at y = 0x175.
constexpr int JewelChoiceCancelTop = 365;
constexpr int JewelChoiceCancelTextY = 0x175;
// 0x62f4ae..0x62f689: 0xa4's two jewels, 80 × 25 from x = 235 every 80, at y = 160, with the text at ftol(x + 40) and
// y = 0xa8.
constexpr float JewelUnmixKindLeft = 235.0f;
constexpr int JewelUnmixKindTop = 160;
constexpr float JewelUnmixKindStep = 80.0f;
constexpr float JewelUnmixKindCenter = 40.0f;
constexpr int JewelUnmixKindTextY = 0xa8;
// 0x62f9c6..0x62fae6: without a jewel, the 80 × 25 cancel at (279.5, 200), its text at y = 0xd0.
constexpr float JewelUnmixCancelLeft = 279.5f;
constexpr float JewelUnmixCancelRight = 359.5f;
constexpr int JewelUnmixCancelTop = 200;
constexpr int JewelUnmixCancelTextY = 0xd0;
// 0x62f69c..0x62f715: with the jewel, 1821 with the free cells (0x402de0) in a 300-byte buffer and 1822, at x = 0xe4
// with 0xc8c8c8c8, in the font the last jewel left (07 Q-C950).
constexpr std::size_t FreeCellsText = 1821;
constexpr std::size_t FreeCellsRoom = 300;
constexpr std::size_t UnmixListText = 1822;
constexpr int UnmixNotesX = 0xe4;
constexpr int FreeCellsY = 0xc5;
constexpr int UnmixListTextY = 0xd4;
constexpr Render::PackedColor UnmixNotesColor{0xc8c8c8c8u};
// 0x62f71a..0x62f9b7: 0x6e5660's list with its bottom corner at (0xe4, height + 0xf0); 10 lower, the OK (188,
// centered at x = 0x112) and the cancel (1002, at 0x16c), 80 × 25 from x = 234.5 and 324.5, with the text 8 lower.
constexpr std::int32_t UnmixListX = 0xe4;
constexpr std::int32_t UnmixListBottom = 0xf0;
constexpr float UnmixButtonsDrop = 10.0f;
constexpr float UnmixOkLeft = 234.5f;
constexpr float UnmixCancelLeft = 324.5f;
constexpr float UnmixCancelRight = 404.5f;
constexpr float UnmixButtonTextDrop = 8.0f;
constexpr std::size_t UnmixOkText = Tables::Texts::RemoveText;
constexpr int UnmixOkCenterX = 0x112;
constexpr int UnmixCancelCenterX = 0x16c;
constexpr std::uint16_t EmptyCell = 0xffff;
// 0x62fbc9..0x62fc12: 0xa5's 471, at y = 0xa5.
constexpr std::size_t JewelWaitText = Tables::Texts::PleaseWaitText;
constexpr int JewelWaitTextY = 0xa5;
// 0x62fd09..0x62febe: 0xa6. "%s%s %s" (0x6d62c8 and 0x6d62d0, equal) with 1801 or 1800 by 0x6e5794, 1816 and 858 in
// a 256-byte buffer, in bold at y = 0x91; the 65 × 25 OK at (287, 170) with 228 at y = 0xb2.
constexpr std::size_t JewelResultText = Tables::Texts::ToText;
constexpr std::size_t JewelResultTail = 858;
constexpr std::size_t JewelResultRoom = 256;
constexpr int JewelResultTextY = 0x91;
constexpr int JewelResultLeft = 287;
constexpr int JewelResultRight = 352;
constexpr int JewelResultTop = 170;
constexpr int JewelResultBottom = 195;
constexpr float JewelResultWidth = 65.0f;
constexpr std::size_t JewelResultOkText = Tables::Texts::ConfirmText;
constexpr int JewelResultOkTextY = 0xb2;

struct Frame
{
    Ui::GameHudContext& context;
    const ModuleStates& states;
};

bool MouseIn(const Frame& frame, int left, int top, int right, int bottom)
{
    const Ui::Point mouse = frame.context.mouse;
    return left <= mouse.x && mouse.x <= right && top <= mouse.y && mouse.y <= bottom;
}

// 0x621b60(slot, x, y, w, h, 0, 0, du, dv, 1, 1, 0): scaled in size and position, without alpha.
void Quad(Frame& frame, std::uint16_t slot, float x, float y, float width, float height, float du, float dv)
{
    Ui::WindowDrawing::Quad(frame.context.sprites, slot, x, y, width, height, du, dv);
}

Core::Expected<std::string_view, std::string> TextOf(const Frame& frame, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(frame.context.texts, index);
    if (!text)
        return Core::Unexpected(std::format("0x62db60: sin el texto {} de Text.bmd", index));
    return *text;
}

// 0x554180(x, y, text, 0, 0, 0): with the DC's font and the colors of 0x6c8e5c and 0x6c8e64; an empty text is not
// drawn, but it is measured anyway and its size in 640 × 480 stays in 0x77f31b8 and 0x77f31bc.
void DrawText(Frame& frame, int x, int y, std::string_view text)
{
    Kernel::HudState& hud = frame.context.hud;
    if (!text.empty())
        frame.context.text.Draw(x, y, text, Render::Text::TextStyle{.font = hud.dcFont, .colors = hud.textColors});
    const Render::Text::TextExtent extent = frame.context.text.Measure(hud.dcFont, text);
    const Core::PixelSize screen = frame.context.sprites.Screen();
    hud.arrowsTextWidth = Render::Text::DesignX(extent.width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
}

// GetTextExtentPointA and 0x554180 at x = center − (cx · 640 / W) / 2.
void DrawCenteredAt(Frame& frame, int centerX, int y, std::string_view text)
{
    const Render::Text::TextExtent extent = frame.context.text.Measure(frame.context.hud.dcFont, text);
    DrawText(frame, Render::Text::CenteredAt(centerX, extent, frame.context.sprites.Screen()), y, text);
}

void DrawCentered(Frame& frame, int y, std::string_view text)
{
    DrawCenteredAt(frame, CenterX, y, text);
}

Core::Expected<void, std::string> DrawCenteredText(Frame& frame, int y, std::size_t index)
{
    auto text = TextOf(frame, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    DrawCentered(frame, y, text.Value());
    return {};
}

// A sprintf into a stack buffer of 0x62db60: what does not fit overwrites the stack, so it stops.
Core::Expected<std::string, std::string> Fits(std::string text, std::size_t room, std::string_view where)
{
    if (text.size() >= room)
        return Core::Unexpected(std::format("{}: el sprintf escribe {} bytes en un buffer de {} y pisa la pila", where,
                                            text.size() + 1, room));
    return text;
}

// The frame of the chaos box, jewel mix and 0x91 dialogs: 0xfc of 213 × 5 at (213, top), the rows of 0xfb of 213 × 40
// from top + 5 and 0xfc again, with the UVs (0, 0, 0.83203125, 0.625).
void DrawTheFrame(Frame& frame, int top, int rows)
{
    Quad(frame, BoxEdgeSlot, BoxLeft, static_cast<float>(top), BoxWidth, BoxEdgeHeight, MessageBoxDu, BoxDv);
    int y = top + static_cast<int>(BoxEdgeHeight);
    for (int row = 0; row < rows; ++row, y += BoxRowStep)
        Quad(frame, BoxRowSlot, BoxLeft, static_cast<float>(y), BoxWidth, BoxRowHeight, MessageBoxDu, BoxDv);
    Quad(frame, BoxEdgeSlot, BoxLeft, static_cast<float>(y), BoxWidth, BoxEdgeHeight, MessageBoxDu, BoxDv);
}

// 0x62e65c..0x62e929: the chaos box mode, without the tail's title.
Core::Expected<void, std::string> DrawTheMixModes(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, MixModeRows);
    int top = MixModeButtonTop;
    for (int button = 0; button < MixModeButtons; ++button, top += MixModeButtonStep)
    {
        const bool hovered = MouseIn(frame, MixModeButtonLeft, top, MixModeButtonRight, top + MixModeButtonHeight);
        sprites.SetColor(hovered ? White : MixModeIdle);
        Quad(frame, MessageBoxSlot, static_cast<float>(MixModeButtonLeft), static_cast<float>(top), MixModeButtonWidth,
             static_cast<float>(MixModeButtonHeight), MessageBoxDu, 1.0f);
        hud.dcFont = Render::Text::FontKind::Bold;
        hud.textColors.text = MixModeTitleColor;
        if (auto drawn =
                DrawCenteredText(frame, top + MixModeTitleDrop, FirstMixModeTitle + static_cast<std::size_t>(button));
            !drawn.HasValue())
            return drawn;
        hud.dcFont = Render::Text::FontKind::Normal;
        hud.textColors.text = DialogTextColors.text;
        const std::span<const MixModeNote> notes = button == 0 ? std::span<const MixModeNote>(RegularMixNotes)
                                                               : std::span<const MixModeNote>(ChaosWeaponNotes);
        for (const MixModeNote& note : notes)
        {
            auto text = TextOf(frame, note.text);
            if (!text.HasValue())
                return Core::Unexpected(std::move(text).Error());
            DrawText(frame, MixModeNotesX, note.y, text.Value());
        }
    }
    sprites.SetColor(White);
    return {};
}

// 0x632323..0x63236d (0x8e's 734), 0x632372..0x6323bc (0xa1's and 0xa2's 1801) and 0x6323c1..0x63240b (0xa4's 1800):
// the title in bold with 0xff0080ff, centered at y = 0x78 + 0xf, which leaves the bold and its color.
Core::Expected<void, std::string> DrawTheHeadTitle(Frame& frame, std::size_t index)
{
    Kernel::HudState& hud = frame.context.hud;
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = MixModeHeadColor;
    return DrawCenteredText(frame, MixModeTitleY, index);
}

// x in [left, right] and y in [top, bottom], edges included: the FCOMs of the floats with the integer mouse.
bool MouseWithin(const Frame& frame, float left, float top, float right, float bottom)
{
    const auto x = static_cast<float>(frame.context.mouse.x);
    const auto y = static_cast<float>(frame.context.mouse.y);
    return left <= x && x <= right && top <= y && y <= bottom;
}

// A jewel mix button: the glColor3f and 0xf0 with the UVs (0, 0, 0.83203125, 1).
void DrawTheJewelButton(Frame& frame, Color color, float x, float y, float width, float height)
{
    frame.context.sprites.SetColor(color);
    Quad(frame, MessageBoxSlot, x, y, width, height, MessageBoxDu, 1.0f);
}

// The Text.bmd texts in the current font, at a fixed x.
Core::Expected<void, std::string> DrawTheNotes(Frame& frame, int x, std::span<const MixModeNote> notes)
{
    for (const MixModeNote& note : notes)
    {
        auto text = TextOf(frame, note.text);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        DrawText(frame, x, note.y, text.Value());
    }
    return {};
}

// The text of a jewel mix cancel or OK: in bold with 0xfffff0c8, centered on `centerX`, and the normal font after (the
// color stays).
Core::Expected<void, std::string> DrawTheJewelButtonText(Frame& frame, int centerX, int y, std::size_t index)
{
    Kernel::HudState& hud = frame.context.hud;
    auto text = TextOf(frame, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = JewelButtonTextColor;
    DrawCenteredAt(frame, centerX, y, text.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    return {};
}

// 0x62e92e..0x62ed05: the jewel mix menu (0xa1). It leaves the text at 0xfffff0c8 and white.
Core::Expected<void, std::string> DrawTheJewelMenu(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, JewelMenuRows);
    float y = JewelMenuButtonTop;
    for (int button = 0; button < MixModeButtons; ++button)
    {
        if (button == 0)
        {
            if (auto drawn = DrawTheNotes(frame, JewelMenuNotesX, JewelMenuNotes); !drawn.HasValue())
                return drawn;
        }
        const bool hovered = MouseWithin(frame, static_cast<float>(MixModeButtonLeft), y,
                                         static_cast<float>(MixModeButtonRight), y + MixModeButtonHeight);
        DrawTheJewelButton(frame, hovered ? White : JewelIdle, static_cast<float>(MixModeButtonLeft), y,
                           MixModeButtonWidth, static_cast<float>(MixModeButtonHeight));
        auto text = TextOf(frame, button == 0 ? MixText : UnmixText);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        hud.dcFont = Render::Text::FontKind::Bold;
        hud.textColors.text = JewelButtonTextColor;
        DrawCentered(frame, static_cast<int>(y + JewelMenuTextDrop), text.Value());
        y += JewelMenuButtonStep;
        hud.dcFont = Render::Text::FontKind::Normal;
        hud.textColors.text = DialogTextColors.text;
    }
    const bool hovered = MouseIn(frame, JewelCancelLeft, JewelMenuCancelTop, JewelCancelRight,
                                 JewelMenuCancelTop + static_cast<int>(JewelButtonHeight));
    DrawTheJewelButton(frame, hovered ? White : JewelLightIdle, static_cast<float>(JewelCancelLeft),
                       static_cast<float>(JewelMenuCancelTop), JewelCancelWidth, JewelButtonHeight);
    if (auto drawn = DrawTheJewelButtonText(frame, JewelCancelCenterX, JewelMenuCancelTextY, JewelCancelText);
        !drawn.HasValue())
        return drawn;
    sprites.SetColor(White);
    return {};
}

// 0x62ee33..0x62f089 and 0x62f4bc..0x62f689: a jewel of 0xa2 or 0xa4. The chosen one (0x6c62e0 equal to its own)
// goes in bold, in (1; 1; 0.2) and with 0xfffff0c8; otherwise, hovered in white and with 0xfffff0c8, and otherwise in
// 0.5. Neither the font nor the text color come back between the two (Q-C950).
void PaintTheJewelKind(Frame& frame, int kind, bool hovered)
{
    Kernel::HudState& hud = frame.context.hud;
    if (frame.states.chaosMix.jewels.kind == kind)
    {
        hud.dcFont = Render::Text::FontKind::Bold;
        frame.context.sprites.SetColor(JewelChosen);
        hud.textColors.text = JewelButtonTextColor;
        return;
    }
    if (hovered)
    {
        frame.context.sprites.SetColor(White);
        hud.textColors.text = JewelButtonTextColor;
        return;
    }
    frame.context.sprites.SetColor(JewelDisabled);
}

// The bundles' buttons, from y down.
Core::Expected<void, std::string> DrawTheJewelBundles(Frame& frame, float y)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    const std::uint8_t chosen = frame.states.chaosMix.jewels.kind;
    auto format = TextOf(frame, JewelBundleText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    for (int bundle = 1; bundle <= JewelBundles; ++bundle)
    {
        // 0x62f0bd..0x62f15c: without a jewel, only the gray; with one, the mouse and the bold with 0xfffff0c8.
        if (chosen == NoDialogItem)
            sprites.SetColor(JewelDisabled);
        else
        {
            const bool hovered = MouseWithin(frame, static_cast<float>(JewelBundleLeft), y,
                                             static_cast<float>(JewelBundleRight), y + JewelBundleHeight);
            sprites.SetColor(hovered ? White : JewelIdle);
            hud.dcFont = Render::Text::FontKind::Bold;
            hud.textColors.text = JewelButtonTextColor;
        }
        Quad(frame, MessageBoxSlot, static_cast<float>(JewelBundleLeft), y, JewelBundleWidth, JewelBundleHeight,
             MessageBoxDu, 1.0f);
        auto written = Fits(Crt::Sprintf(format.Value(), bundle * JewelsPerBundle, bundle * ZenPerBundle),
                            JewelBundleRoom, "0x62f1dc");
        if (!written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        DrawCentered(frame, static_cast<int>(y + JewelMenuTextDrop), written.Value());
        hud.dcFont = Render::Text::FontKind::Normal;
        y += JewelBundleStep;
        hud.textColors.text = DialogTextColors.text;
    }
    return {};
}

// 0x62ed0a..0x62f36c: 0xa2's jewel and bundle. It leaves the text at 0xfffff0c8 and white.
Core::Expected<void, std::string> DrawTheJewelChoice(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, JewelChoiceRows);
    float y = JewelChoiceTop;
    if (auto drawn = DrawTheNotes(frame, JewelChoiceNotesX, JewelChoiceNotes); !drawn.HasValue())
        return drawn;
    for (int kind = 0; kind < 2; ++kind)
    {
        // 0x62ee33..0x62ee41: ftol(k · 90), integer, and back to float for the x.
        const int offset = static_cast<int>(static_cast<float>(kind) * JewelKindStep);
        const float x = static_cast<float>(offset) + static_cast<float>(JewelKindLeft);
        PaintTheJewelKind(frame, kind, MouseWithin(frame, x, y, x + JewelKindWidth, y + JewelButtonHeight));
        Quad(frame, MessageBoxSlot, x, y, JewelKindWidth, JewelButtonHeight, MessageBoxDu, 1.0f);
        auto text = TextOf(frame, FirstJewelKindText + static_cast<std::size_t>(kind));
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        DrawCenteredAt(frame, static_cast<int>(static_cast<float>(offset) + static_cast<float>(JewelKindCenter)),
                       static_cast<int>(y + JewelKindTextDrop), text.Value());
    }
    hud.dcFont = Render::Text::FontKind::Normal;
    y += JewelKindRowStep;
    hud.textColors.text = DialogTextColors.text;
    if (auto drawn = DrawTheJewelBundles(frame, y); !drawn.HasValue())
        return drawn;
    const bool hovered = MouseIn(frame, JewelCancelLeft, JewelChoiceCancelTop, JewelCancelRight,
                                 JewelChoiceCancelTop + static_cast<int>(JewelButtonHeight));
    DrawTheJewelButton(frame, hovered ? White : JewelIdle, static_cast<float>(JewelCancelLeft),
                       static_cast<float>(JewelChoiceCancelTop), JewelCancelWidth, JewelButtonHeight);
    if (auto drawn = DrawTheJewelButtonText(frame, JewelCancelCenterX, JewelChoiceCancelTextY, JewelCancelText);
        !drawn.HasValue())
        return drawn;
    sprites.SetColor(White);
    return {};
}

// 0x402de0: the empty cells (type −1) of the inventory's 64.
std::int32_t FreeCellsOf(const Kernel::WorldState& world)
{
    return static_cast<std::int32_t>(std::ranges::count_if(world.Inventory().cells, [](const Kernel::ItemState& cell)
                                                           { return cell.id == EmptyCell; }));
}

// The two jewels' buttons of the unmixing.
Core::Expected<void, std::string> DrawTheUnmixKinds(Frame& frame)
{
    float x = JewelUnmixKindLeft;
    for (int kind = 0; kind < 2; ++kind)
    {
        PaintTheJewelKind(frame, kind,
                          MouseWithin(frame, x, static_cast<float>(JewelUnmixKindTop), x + JewelKindWidth,
                                      static_cast<float>(JewelUnmixKindTop) + JewelButtonHeight));
        Quad(frame, MessageBoxSlot, x, static_cast<float>(JewelUnmixKindTop), JewelKindWidth, JewelButtonHeight,
             MessageBoxDu, 1.0f);
        auto text = TextOf(frame, FirstJewelKindText + static_cast<std::size_t>(kind));
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        DrawCenteredAt(frame, static_cast<int>(x + JewelUnmixKindCenter), JewelUnmixKindTextY, text.Value());
        x += JewelUnmixKindStep;
    }
    return {};
}

// Without a jewel, only the cancel.
Core::Expected<void, std::string> DrawTheUnmixCancelAlone(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    const bool hovered =
        MouseWithin(frame, JewelUnmixCancelLeft, static_cast<float>(JewelUnmixCancelTop), JewelUnmixCancelRight,
                    static_cast<float>(JewelUnmixCancelTop) + JewelButtonHeight);
    DrawTheJewelButton(frame, hovered ? White : JewelIdle, JewelUnmixCancelLeft,
                       static_cast<float>(JewelUnmixCancelTop), JewelKindWidth, JewelButtonHeight);
    if (auto drawn = DrawTheJewelButtonText(frame, JewelCancelCenterX, JewelUnmixCancelTextY, JewelCancelText);
        !drawn.HasValue())
        return drawn;
    hud.textColors.text = DialogTextColors.text;
    // 0x62e914
    sprites.SetColor(White);
    return {};
}

// 1821 with the free cells and 1822.
Core::Expected<void, std::string> DrawTheUnmixNotes(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    auto format = TextOf(frame, FreeCellsText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    auto written = Fits(Crt::Sprintf(format.Value(), FreeCellsOf(frame.context.world)), FreeCellsRoom, "0x62f6bd");
    if (!written.HasValue())
        return Core::Unexpected(std::move(written).Error());
    hud.textColors.text = UnmixNotesColor;
    sprites.SetColor(White);
    DrawText(frame, UnmixNotesX, FreeCellsY, written.Value());
    auto list = TextOf(frame, UnmixListText);
    if (!list.HasValue())
        return Core::Unexpected(std::move(list).Error());
    DrawText(frame, UnmixNotesX, UnmixListTextY, list.Value());
    return {};
}

Core::Expected<void, std::string> DrawTheUnmixButtons(Frame& frame, ChaosMix::JewelBundleList& bundles)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    // 0x62f73e..0x62f785: the OK, with the color and the blend the list left.
    const float top = static_cast<float>(bundles.height + UnmixListBottom) + UnmixButtonsDrop;
    Quad(frame, MessageBoxSlot, UnmixOkLeft, top, JewelKindWidth, JewelButtonHeight, MessageBoxDu, 1.0f);
    // 0x62f78a..0x62f807: with a chosen one (the vtable + 0x64), the text at 0xfffff0c8 and (1; 1; 0.2); without it,
    // 0.5 and the text color there was.
    if (ChaosMix::ChosenBundle(bundles))
    {
        hud.textColors.text = JewelButtonTextColor;
        sprites.SetColor(JewelChosen);
    }
    else
        sprites.SetColor(JewelDisabled);
    auto ok = TextOf(frame, UnmixOkText);
    if (!ok.HasValue())
        return Core::Unexpected(std::move(ok).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    const int textY = static_cast<int>(top + UnmixButtonTextDrop);
    DrawCenteredAt(frame, UnmixOkCenterX, textY, ok.Value());
    // 0x62f875..0x62f9b7: the cancel, white with the mouse in [324.5, 404.5] × [y, y + 25] and 0.7 otherwise, with the
    // text in bold and 0xfffff0c8; then the normal font and the text in white.
    const bool hovered = MouseWithin(frame, UnmixCancelLeft, top, UnmixCancelRight, top + JewelButtonHeight);
    DrawTheJewelButton(frame, hovered ? White : JewelIdle, UnmixCancelLeft, top, JewelKindWidth, JewelButtonHeight);
    auto cancel = TextOf(frame, JewelCancelText);
    if (!cancel.HasValue())
        return Core::Unexpected(std::move(cancel).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = JewelButtonTextColor;
    DrawCenteredAt(frame, UnmixCancelCenterX, textY, cancel.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    hud.textColors.text = DialogTextColors.text;
    return {};
}

// 0x62f371..0x62fae6: unmixing a bundle (0xa4). Without a jewel, the two jewels and the cancel, and the text in white
// at the end; with one, the jewels, 1821 and 1822, 0x6e5660's list (ChaosMix/JewelBundleList), the OK and the cancel.
Core::Expected<void, std::string> DrawTheJewelUnmix(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    const std::uint8_t chosen = frame.states.chaosMix.jewels.kind;
    sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, chosen == NoDialogItem ? JewelUnmixShortRows : JewelUnmixRows);
    if (auto drawn = DrawTheUnmixKinds(frame); !drawn.HasValue())
        return drawn;
    if (chosen == NoDialogItem)
        return DrawTheUnmixCancelAlone(frame);
    if (auto drawn = DrawTheUnmixNotes(frame); !drawn.HasValue())
        return drawn;
    // 0x62f71a..0x62f739: the list's corner (0x45a9d0) and its drawing (0x402b20 → 0x4832e0).
    ChaosMix::JewelBundleList& bundles = frame.states.chaosMix.jewels.bundles;
    if (auto drawn = ChaosMix::DrawTheBundleList(frame.context, frame.states.chaosMix.jewels, UnmixListX,
                                                 bundles.height + UnmixListBottom);
        !drawn.HasValue())
        return drawn;
    if (auto drawn = DrawTheUnmixButtons(frame, bundles); !drawn.HasValue())
        return drawn;
    // 0x62e914
    sprites.SetColor(White);
    return {};
}

// 0x62faeb..0x62fc1a: the BC wait (0xa5), 471 centered at x = 0x13f.
Core::Expected<void, std::string> DrawTheJewelWait(Frame& frame)
{
    frame.context.sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, JewelNoteRows);
    auto text = TextOf(frame, JewelWaitText);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    DrawCenteredAt(frame, JewelCancelCenterX, JewelWaitTextY, text.Value());
    return {};
}

// 0x62fc1f..0x62febe and 0x6313fa: the result (0xa6). It leaves the text at 0xfffff0c8 and white.
Core::Expected<void, std::string> DrawTheJewelResult(Frame& frame)
{
    Render::SpriteBatch& sprites = frame.context.sprites;
    Kernel::HudState& hud = frame.context.hud;
    sprites.SetColor(White);
    DrawTheFrame(frame, MixModeTop, JewelNoteRows);
    auto title = TextOf(frame, frame.states.chaosMix.jewels.mode == 0 ? MixText : UnmixText);
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    auto result = TextOf(frame, JewelResultText);
    if (!result.HasValue())
        return Core::Unexpected(std::move(result).Error());
    auto tail = TextOf(frame, JewelResultTail);
    if (!tail.HasValue())
        return Core::Unexpected(std::move(tail).Error());
    auto written =
        Fits(Crt::Sprintf("%s%s %s", title.Value(), result.Value(), tail.Value()), JewelResultRoom, "0x62fd43");
    if (!written.HasValue())
        return Core::Unexpected(std::move(written).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    DrawCenteredAt(frame, JewelCancelCenterX, JewelResultTextY, written.Value());
    const bool hovered = MouseIn(frame, JewelResultLeft, JewelResultTop, JewelResultRight, JewelResultBottom);
    DrawTheJewelButton(frame, hovered ? White : JewelLightIdle, static_cast<float>(JewelResultLeft),
                       static_cast<float>(JewelResultTop), JewelResultWidth, JewelButtonHeight);
    auto ok = TextOf(frame, JewelResultOkText);
    if (!ok.HasValue())
        return Core::Unexpected(std::move(ok).Error());
    hud.textColors.text = JewelButtonTextColor;
    DrawCenteredAt(frame, JewelCancelCenterX, JewelResultOkTextY, ok.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    sprites.SetColor(White);
    return {};
}

using JewelDrawing = Core::Expected<void, std::string> (*)(Frame&);
std::optional<JewelDrawing> JewelDrawingOf(std::int32_t id)
{
    switch (id)
    {
    case JewelMenuDialog:
        return &DrawTheJewelMenu;
    case JewelChoiceDialog:
        return &DrawTheJewelChoice;
    case JewelUnmixDialog:
        return &DrawTheJewelUnmix;
    case JewelWaitDialog:
        return &DrawTheJewelWait;
    case JewelResultDialog:
        return &DrawTheJewelResult;
    default:
        return std::nullopt;
    }
}

// The stop of a dialog that is not from CL8, with the wave of its step.
Core::Unexpected<std::string> CutTheDialog(std::int32_t id)
{
    const DialogRoute route = DialogRouteOf(id);
    std::string_view wave = "CL9";
    if (route.step == DialogStep::Cut)
        wave = route.wave;
    return Core::Unexpected(std::format("0x62db60: el dibujo del diálogo {:#x} es de la {}", id, wave));
}

Core::Expected<void, std::string> DrawTheDialogBody(Frame& frame, std::int32_t id)
{
    if (id == ChaosMixModeDialog)
        return DrawTheMixModes(frame);
    if (const auto jewel = JewelDrawingOf(id))
        return (*jewel)(frame);
    return CutTheDialog(id);
}

Core::Expected<void, std::string> DrawTheDialogTail(Frame& frame, std::int32_t id)
{
    // 0x631432: the table 0x632bf0 takes 0x8e to 0x632323.
    if (id == ChaosMixModeDialog)
        return DrawTheHeadTitle(frame, MixModeTitle);
    // 0x632372 and 0x6323c1; 0xa5 and 0xa6 go to 0x632aec, with nothing.
    if (id == JewelMenuDialog || id == JewelChoiceDialog)
        return DrawTheHeadTitle(frame, MixText);
    if (id == JewelUnmixDialog)
        return DrawTheHeadTitle(frame, UnmixText);
    return {};
}
// Whether a season1 document draws the view's group; the rest are drawn from the view, as they were.
bool HasADocument(const Ui::DialogView& view)
{
    return view.layer == Ui::DialogLayer::Menu || view.layer == Ui::DialogLayer::Notice;
}

// The view shown by the documents, or drawn as the ported drawing did. The port always gets it, so that a document
// hides.
Core::Expected<void, std::string> DrawTheFilledDialog(Ui::GameHudContext& context, const ModuleStates& states)
{
    Ui::DialogView view;
    const auto filled = FillTheOpenDialog(context, states, view);
    const Ui::DialogPorts* ports = states.dialogs;
    if (filled.HasValue() && ports != nullptr && ports->show)
    {
        ports->show(view);
        if (HasADocument(view))
        {
            LeaveTheBatchAsTheDrawing(context.sprites, view);
            return {};
        }
    }
    DrawTheDialogView(context, view);
    return filled;
}
} // namespace

Core::Expected<void, std::string> DrawTheGameDialogs(Ui::GameHudContext& context, const ModuleStates& states)
{
    const std::int32_t id = context.world.Dialogs().current;
    if (FillsTheDialog(id))
        return DrawTheFilledDialog(context, states);
    Frame frame{.context = context, .states = states};
    Render::SpriteBatch& sprites = context.sprites;
    // 0x62db60..0x62dba1: 0x6c8e70 at 0x100 (read by 0x553ae0, which does not run here), no blend, white, the normal
    // font in the DC and the text colors.
    sprites.SetBlend(BlendMode::Opaque);
    sprites.SetColor(White);
    context.hud.dcFont = Render::Text::FontKind::Normal;
    context.hud.textColors = DialogTextColors;
    if (auto drawn = DrawTheDialogBody(frame, id); !drawn.HasValue())
        return drawn;
    // 0x63140b: the normal blend and the tail's texts.
    sprites.SetBlend(BlendMode::Alpha);
    return DrawTheDialogTail(frame, id);
}
} // namespace Client::Hud::Dialogs
