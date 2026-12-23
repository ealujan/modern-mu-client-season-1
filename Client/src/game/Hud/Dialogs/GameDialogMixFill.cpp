#include "Hud/Dialogs/GameDialogFillParts.h"

#include "ChaosMix/ChaosMixState.h"
#include "ChaosMix/JewelBundleList.h"
#include "Core/Expected.h"
#include "Crt/SprintfFormat.h"
#include "Hud/ModuleStates.h"
#include "Items/ItemsState.h"
#include "Kernel/ItemState.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Tables/TextIndex.h"
#include "Ui/DialogRows.h"
#include "Ui/DialogView.h"
#include "Ui/GameHudContext.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// 0x62db60's chaos box mode and jewel mix (dialogs Task 9). Each text is drawn with the glColor3f of the button before
// it, so the view's rows keep that tint; the buttons and the rows keep the original's order (rowsBefore).
namespace Client::Hud::Dialogs
{
namespace
{
using Items::NoDialogItem;

// Half of 640: 0x554180's centered texts (0x140 − (cx · 640 / W) / 2).
constexpr int CenterX = 0x140;
// 0x62dba1: the text's colour, white.
constexpr Render::PackedColor WhiteText{0xffffffffu};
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

// A sprintf into a stack buffer of 0x62db60: what does not fit overwrites the stack, so it stops.
Core::Expected<std::string, std::string> Fits(std::string text, std::size_t room, std::string_view where)
{
    if (text.size() >= room)
        return Core::Unexpected(std::format("{}: el sprintf escribe {} bytes en un buffer de {} y pisa la pila", where,
                                            text.size() + 1, room));
    return text;
}

// The pieces of one dialog: `tint` is the glColor3f set now.
struct Mix
{
    Fill& fill;
    std::string_view tint = "normal";
};

// A text in the DC's font and colors, at x (its centre with `centered`). `kind` is "normal", "rotulo" (the buttons'
// 0xfffff0c8), "titulo" or "heredado", when the game did not choose them for this text.
Ui::DialogRowView RowOf(Mix& mix, const Ui::DialogRowPlace& place, std::string_view bytes)
{
    std::vector<Ui::DialogRowView> row;
    Ui::AddDialogRow(mix.fill.context, row, place, bytes);
    row.front().tint = std::string(mix.tint);
    return std::move(row.front());
}

void AddRow(Mix& mix, const Ui::DialogRowPlace& place, std::string_view bytes)
{
    mix.fill.view.rows.push_back(RowOf(mix, place, bytes));
}

// The Text.bmd texts in the current font, at a fixed x.
Core::Expected<void, std::string> AddNotes(Mix& mix, int x, std::span<const MixModeNote> notes)
{
    for (const MixModeNote& note : notes)
    {
        auto text = TextOf(mix.fill, note.text);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        AddRow(mix, {.x = x, .y = note.y, .centered = false}, text.Value());
    }
    return {};
}

// 0xf0 in `state`'s color (Ui::MixTintOf), which stays for what is drawn after it.
void AddButton(Mix& mix, std::string_view art, std::string_view state, float x, float y, float width, float height)
{
    mix.tint = Ui::MixTintOf(art, state);
    mix.fill.view.buttons.push_back({.art = std::string(art),
                                     .state = std::string(state),
                                     .x = x,
                                     .y = y,
                                     .width = width,
                                     .height = height,
                                     .rowsBefore = mix.fill.view.rows.size()});
}

// The last button's text.
void AddLabel(Mix& mix, int centerX, int y, std::string_view kind, std::string_view bytes)
{
    Ui::DialogButtonView& button = mix.fill.view.buttons.back();
    button.labelRow = RowOf(mix, {.x = centerX, .y = y, .kind = kind}, bytes);
    button.label = button.labelRow.text;
}

// x in [left, right] and y in [top, bottom], edges included: the FCOMs of the floats with the integer mouse.
bool MouseWithin(const Mix& mix, float left, float top, float right, float bottom)
{
    const auto x = static_cast<float>(mix.fill.context.mouse.x);
    const auto y = static_cast<float>(mix.fill.context.mouse.y);
    return left <= x && x <= right && top <= y && y <= bottom;
}

std::string_view LitState(bool hovered)
{
    return hovered ? "encima" : "normal";
}

// The text of a jewel mix cancel or OK: in bold with 0xfffff0c8, and the normal font after (the color stays).
Core::Expected<void, std::string> AddJewelButtonText(Mix& mix, int centerX, int y, std::size_t index)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    auto text = TextOf(mix.fill, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = JewelButtonTextColor;
    AddLabel(mix, centerX, y, "rotulo", text.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    return {};
}

// 0x62e65c..0x62e929: the chaos box mode, without the tail's title.
Core::Expected<void, std::string> FillTheMixModes(Mix& mix)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    int top = MixModeButtonTop;
    for (int button = 0; button < MixModeButtons; ++button, top += MixModeButtonStep)
    {
        const bool hovered = MouseInClosed(mix.fill, {.x = MixModeButtonLeft,
                                                      .y = top,
                                                      .width = MixModeButtonRight - MixModeButtonLeft,
                                                      .height = MixModeButtonHeight});
        AddButton(mix, "caja", LitState(hovered), static_cast<float>(MixModeButtonLeft), static_cast<float>(top),
                  MixModeButtonWidth, static_cast<float>(MixModeButtonHeight));
        hud.dcFont = Render::Text::FontKind::Bold;
        hud.textColors.text = MixModeTitleColor;
        auto title = TextOf(mix.fill, FirstMixModeTitle + static_cast<std::size_t>(button));
        if (!title.HasValue())
            return Core::Unexpected(std::move(title).Error());
        AddLabel(mix, CenterX, top + MixModeTitleDrop, "rotulo", title.Value());
        hud.dcFont = Render::Text::FontKind::Normal;
        hud.textColors.text = WhiteText;
        const std::span<const MixModeNote> notes = button == 0 ? std::span<const MixModeNote>(RegularMixNotes)
                                                               : std::span<const MixModeNote>(ChaosWeaponNotes);
        if (auto added = AddNotes(mix, MixModeNotesX, notes); !added.HasValue())
            return added;
    }
    return {};
}

// 0x62e92e..0x62ed05: the jewel mix menu (0xa1). It leaves the text at 0xfffff0c8.
Core::Expected<void, std::string> FillTheJewelMenu(Mix& mix)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    float y = JewelMenuButtonTop;
    for (int button = 0; button < MixModeButtons; ++button)
    {
        if (button == 0)
        {
            if (auto added = AddNotes(mix, JewelMenuNotesX, JewelMenuNotes); !added.HasValue())
                return added;
        }
        const bool hovered = MouseWithin(mix, static_cast<float>(MixModeButtonLeft), y,
                                         static_cast<float>(MixModeButtonRight), y + MixModeButtonHeight);
        AddButton(mix, "caja", LitState(hovered), static_cast<float>(MixModeButtonLeft), y, MixModeButtonWidth,
                  static_cast<float>(MixModeButtonHeight));
        auto text = TextOf(mix.fill, button == 0 ? MixText : UnmixText);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        hud.dcFont = Render::Text::FontKind::Bold;
        hud.textColors.text = JewelButtonTextColor;
        AddLabel(mix, CenterX, static_cast<int>(y + JewelMenuTextDrop), "rotulo", text.Value());
        y += JewelMenuButtonStep;
        hud.dcFont = Render::Text::FontKind::Normal;
        hud.textColors.text = WhiteText;
    }
    const bool hovered = MouseInClosed(mix.fill, {.x = JewelCancelLeft,
                                                  .y = JewelMenuCancelTop,
                                                  .width = JewelCancelRight - JewelCancelLeft,
                                                  .height = static_cast<int>(JewelButtonHeight)});
    AddButton(mix, "caja-clara", LitState(hovered), static_cast<float>(JewelCancelLeft),
              static_cast<float>(JewelMenuCancelTop), JewelCancelWidth, JewelButtonHeight);
    return AddJewelButtonText(mix, JewelCancelCenterX, JewelMenuCancelTextY, JewelCancelText);
}

// 0x62ee33..0x62f089 and 0x62f4bc..0x62f689: a jewel of 0xa2 or 0xa4. The chosen one (0x6c62e0 equal to its own)
// goes in bold, in (1; 1; 0.2) and with 0xfffff0c8; otherwise, hovered in white and with 0xfffff0c8, and otherwise in
// 0.5. Neither the font nor the text color come back between the two (Q-C950). The button's state.
std::string_view PaintTheJewelKind(Mix& mix, int kind, bool hovered)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    if (mix.fill.states.chaosMix.jewels.kind == kind)
    {
        hud.dcFont = Render::Text::FontKind::Bold;
        hud.textColors.text = JewelButtonTextColor;
        return "elegido";
    }
    if (hovered)
    {
        hud.textColors.text = JewelButtonTextColor;
        return "encima";
    }
    return "no-elegido";
}

// One jewel's button, its name under it: the chosen one's is the only one whose font and color the game chose.
Core::Expected<void, std::string> AddTheJewelKind(Mix& mix, int kind, const Ui::Rect& label, float x, float y)
{
    const std::string_view state =
        PaintTheJewelKind(mix, kind, MouseWithin(mix, x, y, x + JewelKindWidth, y + JewelButtonHeight));
    AddButton(mix, "caja", state, x, y, JewelKindWidth, JewelButtonHeight);
    auto text = TextOf(mix.fill, FirstJewelKindText + static_cast<std::size_t>(kind));
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddLabel(mix, label.x, label.y, state == "elegido" ? "rotulo" : "heredado", text.Value());
    return {};
}

// The bundles' buttons, from y down.
Core::Expected<void, std::string> FillTheJewelBundles(Mix& mix, float y)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    const std::uint8_t chosen = mix.fill.states.chaosMix.jewels.kind;
    auto format = TextOf(mix.fill, JewelBundleText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    for (int bundle = 1; bundle <= JewelBundles; ++bundle)
    {
        // 0x62f0bd..0x62f15c: without a jewel, only the gray; with one, the mouse and the bold with 0xfffff0c8.
        std::string_view state = "gris";
        if (chosen != NoDialogItem)
        {
            state = LitState(MouseWithin(mix, static_cast<float>(JewelBundleLeft), y,
                                         static_cast<float>(JewelBundleRight), y + JewelBundleHeight));
            hud.dcFont = Render::Text::FontKind::Bold;
            hud.textColors.text = JewelButtonTextColor;
        }
        AddButton(mix, "caja", state, static_cast<float>(JewelBundleLeft), y, JewelBundleWidth, JewelBundleHeight);
        auto written = Fits(Crt::Sprintf(format.Value(), bundle * JewelsPerBundle, bundle * ZenPerBundle),
                            JewelBundleRoom, "0x62f1dc");
        if (!written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        AddLabel(mix, CenterX, static_cast<int>(y + JewelMenuTextDrop), chosen == NoDialogItem ? "normal" : "rotulo",
                 written.Value());
        hud.dcFont = Render::Text::FontKind::Normal;
        y += JewelBundleStep;
        hud.textColors.text = WhiteText;
    }
    return {};
}

// 0x62ed0a..0x62f36c: 0xa2's jewel and bundle. It leaves the text at 0xfffff0c8.
Core::Expected<void, std::string> FillTheJewelChoice(Mix& mix)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    float y = JewelChoiceTop;
    if (auto added = AddNotes(mix, JewelChoiceNotesX, JewelChoiceNotes); !added.HasValue())
        return added;
    for (int kind = 0; kind < 2; ++kind)
    {
        // 0x62ee33..0x62ee41: ftol(k · 90), integer, and back to float for the x.
        const int offset = static_cast<int>(static_cast<float>(kind) * JewelKindStep);
        const float x = static_cast<float>(offset) + static_cast<float>(JewelKindLeft);
        const Ui::Rect label{.x = static_cast<int>(static_cast<float>(offset) + static_cast<float>(JewelKindCenter)),
                             .y = static_cast<int>(y + JewelKindTextDrop)};
        if (auto added = AddTheJewelKind(mix, kind, label, x, y); !added.HasValue())
            return added;
    }
    hud.dcFont = Render::Text::FontKind::Normal;
    y += JewelKindRowStep;
    hud.textColors.text = WhiteText;
    if (auto added = FillTheJewelBundles(mix, y); !added.HasValue())
        return added;
    const bool hovered = MouseInClosed(mix.fill, {.x = JewelCancelLeft,
                                                  .y = JewelChoiceCancelTop,
                                                  .width = JewelCancelRight - JewelCancelLeft,
                                                  .height = static_cast<int>(JewelButtonHeight)});
    AddButton(mix, "caja", LitState(hovered), static_cast<float>(JewelCancelLeft),
              static_cast<float>(JewelChoiceCancelTop), JewelCancelWidth, JewelButtonHeight);
    return AddJewelButtonText(mix, JewelCancelCenterX, JewelChoiceCancelTextY, JewelCancelText);
}

// 0x402de0: the empty cells (type −1) of the inventory's 64.
std::int32_t FreeCellsOf(const Kernel::WorldState& world)
{
    return static_cast<std::int32_t>(std::ranges::count_if(world.Inventory().cells, [](const Kernel::ItemState& cell)
                                                           { return cell.id == EmptyCell; }));
}

// Without a jewel, only the cancel.
Core::Expected<void, std::string> FillTheUnmixCancelAlone(Mix& mix)
{
    const bool hovered =
        MouseWithin(mix, JewelUnmixCancelLeft, static_cast<float>(JewelUnmixCancelTop), JewelUnmixCancelRight,
                    static_cast<float>(JewelUnmixCancelTop) + JewelButtonHeight);
    AddButton(mix, "caja", LitState(hovered), JewelUnmixCancelLeft, static_cast<float>(JewelUnmixCancelTop),
              JewelKindWidth, JewelButtonHeight);
    if (auto added = AddJewelButtonText(mix, JewelCancelCenterX, JewelUnmixCancelTextY, JewelCancelText);
        !added.HasValue())
        return added;
    mix.fill.context.hud.textColors.text = WhiteText;
    return {};
}

// 1821 with the free cells and 1822, in white whatever the jewels left.
Core::Expected<void, std::string> FillTheUnmixNotes(Mix& mix)
{
    auto format = TextOf(mix.fill, FreeCellsText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    auto written = Fits(Crt::Sprintf(format.Value(), FreeCellsOf(mix.fill.context.world)), FreeCellsRoom, "0x62f6bd");
    if (!written.HasValue())
        return Core::Unexpected(std::move(written).Error());
    mix.fill.context.hud.textColors.text = UnmixNotesColor;
    mix.tint = "normal";
    AddRow(mix, {.x = UnmixNotesX, .y = FreeCellsY, .centered = false, .kind = "heredado"}, written.Value());
    auto list = TextOf(mix.fill, UnmixListText);
    if (!list.HasValue())
        return Core::Unexpected(std::move(list).Error());
    AddRow(mix, {.x = UnmixNotesX, .y = UnmixListTextY, .centered = false, .kind = "heredado"}, list.Value());
    return {};
}

Core::Expected<void, std::string> FillTheUnmixButtons(Mix& mix, ChaosMix::JewelBundleList& bundles)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    // 0x62f73e..0x62f785: the OK, with the color the list left, which is white.
    const float top = static_cast<float>(bundles.height + UnmixListBottom) + UnmixButtonsDrop;
    AddButton(mix, "caja", "blanco", UnmixOkLeft, top, JewelKindWidth, JewelButtonHeight);
    // 0x62f78a..0x62f807: with a chosen one (the vtable + 0x64), the text at 0xfffff0c8 and (1; 1; 0.2); without it,
    // 0.5 and the text color there was.
    const bool chosen = ChaosMix::ChosenBundle(bundles).has_value();
    if (chosen)
        hud.textColors.text = JewelButtonTextColor;
    mix.tint = chosen ? "elegido" : "gris";
    auto ok = TextOf(mix.fill, UnmixOkText);
    if (!ok.HasValue())
        return Core::Unexpected(std::move(ok).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    const int textY = static_cast<int>(top + UnmixButtonTextDrop);
    AddLabel(mix, UnmixOkCenterX, textY, chosen ? "rotulo" : "heredado", ok.Value());
    // 0x62f875..0x62f9b7: the cancel, white with the mouse in [324.5, 404.5] × [y, y + 25] and 0.7 otherwise, with the
    // text in bold and 0xfffff0c8; then the normal font and the text in white.
    const bool hovered = MouseWithin(mix, UnmixCancelLeft, top, UnmixCancelRight, top + JewelButtonHeight);
    AddButton(mix, "caja", LitState(hovered), UnmixCancelLeft, top, JewelKindWidth, JewelButtonHeight);
    auto cancel = TextOf(mix.fill, JewelCancelText);
    if (!cancel.HasValue())
        return Core::Unexpected(std::move(cancel).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = JewelButtonTextColor;
    AddLabel(mix, UnmixCancelCenterX, textY, "rotulo", cancel.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    hud.textColors.text = WhiteText;
    return {};
}

// The two jewels' buttons of the unmixing.
Core::Expected<void, std::string> FillTheUnmixKinds(Mix& mix)
{
    float x = JewelUnmixKindLeft;
    for (int kind = 0; kind < 2; ++kind)
    {
        const Ui::Rect label{.x = static_cast<int>(x + JewelUnmixKindCenter), .y = JewelUnmixKindTextY};
        if (auto added = AddTheJewelKind(mix, kind, label, x, static_cast<float>(JewelUnmixKindTop)); !added.HasValue())
            return added;
        x += JewelUnmixKindStep;
    }
    return {};
}

// 0x62f371..0x62fae6: unmixing a bundle (0xa4). Without a jewel, the two jewels and the cancel, and the text in white
// at the end; with one, the jewels, 1821 and 1822, 0x6e5660's list (ChaosMix/JewelBundleList), the OK and the cancel.
Core::Expected<void, std::string> FillTheJewelUnmix(Mix& mix)
{
    const bool none = mix.fill.states.chaosMix.jewels.kind == NoDialogItem;
    mix.fill.view.frameRows = none ? JewelUnmixShortRows : JewelUnmixRows;
    if (auto added = FillTheUnmixKinds(mix); !added.HasValue())
        return added;
    if (none)
        return FillTheUnmixCancelAlone(mix);
    if (auto added = FillTheUnmixNotes(mix); !added.HasValue())
        return added;
    // 0x62f71a..0x62f739: the list's corner (0x45a9d0) and its drawing (0x402b20 → 0x4832e0).
    ChaosMix::JewelBundleList& bundles = mix.fill.states.chaosMix.jewels.bundles;
    mix.fill.view.buttonsBeforeList = mix.fill.view.buttons.size();
    if (auto listed = ChaosMix::FillTheBundleList(mix.fill.context, mix.fill.states.chaosMix.jewels, UnmixListX,
                                                  bundles.height + UnmixListBottom, mix.fill.view);
        !listed.HasValue())
        return listed;
    return FillTheUnmixButtons(mix, bundles);
}

// 0x62faeb..0x62fc1a: the BC wait (0xa5), 471 centered at x = 0x13f.
Core::Expected<void, std::string> FillTheJewelWait(Mix& mix)
{
    auto text = TextOf(mix.fill, JewelWaitText);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddRow(mix, {.x = JewelCancelCenterX, .y = JewelWaitTextY}, text.Value());
    return {};
}

// 0x62fc1f..0x62febe and 0x6313fa: the result (0xa6). It leaves the text at 0xfffff0c8.
Core::Expected<void, std::string> FillTheJewelResult(Mix& mix)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    auto title = TextOf(mix.fill, mix.fill.states.chaosMix.jewels.mode == 0 ? MixText : UnmixText);
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    auto result = TextOf(mix.fill, JewelResultText);
    if (!result.HasValue())
        return Core::Unexpected(std::move(result).Error());
    auto tail = TextOf(mix.fill, JewelResultTail);
    if (!tail.HasValue())
        return Core::Unexpected(std::move(tail).Error());
    auto written =
        Fits(Crt::Sprintf("%s%s %s", title.Value(), result.Value(), tail.Value()), JewelResultRoom, "0x62fd43");
    if (!written.HasValue())
        return Core::Unexpected(std::move(written).Error());
    hud.dcFont = Render::Text::FontKind::Bold;
    AddRow(mix, {.x = JewelCancelCenterX, .y = JewelResultTextY}, written.Value());
    const bool hovered = MouseInClosed(mix.fill, {.x = JewelResultLeft,
                                                  .y = JewelResultTop,
                                                  .width = JewelResultRight - JewelResultLeft,
                                                  .height = JewelResultBottom - JewelResultTop});
    AddButton(mix, "caja-clara", LitState(hovered), static_cast<float>(JewelResultLeft),
              static_cast<float>(JewelResultTop), JewelResultWidth, JewelButtonHeight);
    auto ok = TextOf(mix.fill, JewelResultOkText);
    if (!ok.HasValue())
        return Core::Unexpected(std::move(ok).Error());
    hud.textColors.text = JewelButtonTextColor;
    AddLabel(mix, JewelCancelCenterX, JewelResultOkTextY, "rotulo", ok.Value());
    hud.dcFont = Render::Text::FontKind::Normal;
    return {};
}

// A dialog of the group: its word, its frame's rows, its body and its title's text (0x632323..0x63240b), if any.
struct MixDialog
{
    std::int32_t id = 0;
    std::string_view kind;
    std::int32_t rows = 0;
    Core::Expected<void, std::string> (*body)(Mix&) = nullptr;
    std::size_t title = 0;
};
constexpr std::array<MixDialog, 6> MixDialogs{{
    {ChaosMixModeDialog, "modo-mezcla", MixModeRows, &FillTheMixModes, MixModeTitle},
    {JewelMenuDialog, "joyas-menu", JewelMenuRows, &FillTheJewelMenu, MixText},
    {JewelChoiceDialog, "joyas-eleccion", JewelChoiceRows, &FillTheJewelChoice, MixText},
    // Its rows by whether a jewel is chosen.
    {JewelUnmixDialog, "joyas-separar", JewelUnmixRows, &FillTheJewelUnmix, UnmixText},
    {JewelWaitDialog, "joyas-espera", JewelNoteRows, &FillTheJewelWait},
    {JewelResultDialog, "joyas-resultado", JewelNoteRows, &FillTheJewelResult},
}};

// The title in bold with 0xff0080ff, centered at y = 0x78 + 0xf, which leaves the bold and its color. White: the body
// ends with 0x62e914.
Core::Expected<void, std::string> AddTheHeadTitle(Mix& mix, std::size_t index)
{
    Kernel::HudState& hud = mix.fill.context.hud;
    hud.dcFont = Render::Text::FontKind::Bold;
    hud.textColors.text = MixModeHeadColor;
    auto text = TextOf(mix.fill, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    mix.tint = "normal";
    AddRow(mix, {.x = CenterX, .y = MixModeTitleY, .kind = "titulo"}, text.Value());
    return {};
}
} // namespace

bool IsAMixDialog(std::int32_t id)
{
    return std::ranges::find(MixDialogs, id, &MixDialog::id) != MixDialogs.end();
}

Core::Expected<void, std::string> FillTheMixDialog(Fill& fill, std::int32_t id)
{
    const auto dialog = std::ranges::find(MixDialogs, id, &MixDialog::id);
    fill.view.layer = Ui::DialogLayer::Mix;
    fill.view.kind = std::string(dialog->kind);
    fill.view.frameTop = MixModeTop;
    fill.view.frameRows = dialog->rows;
    Mix mix{.fill = fill};
    if (auto filled = dialog->body(mix); !filled.HasValue())
        return filled;
    if (dialog->title == 0)
        return {};
    return AddTheHeadTitle(mix, dialog->title);
}
} // namespace Client::Hud::Dialogs
