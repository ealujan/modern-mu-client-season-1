#include "Hud/Dialogs/GameDialogFillParts.h"

#include "ChaosMix/ChaosMixState.h"
#include "Core/Expected.h"
#include "Crt/SprintfFormat.h"
#include "Hud/ModuleStates.h"
#include "Items/ItemsState.h"
#include "Kernel/ItemState.h"
#include "Kernel/PersonalShopState.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Social/SocialState.h"
#include "Tables/TextIndex.h"
#include "Ui/ChatInput.h"
#include "Ui/DialogRows.h"
#include "Ui/DialogView.h"
#include "Ui/Dialogs.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiState.h"
#include "Ui/KitColors.h"
#include "Ui/OldControls.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Hud::Dialogs
{
namespace
{
// Half of 640: 0x554180's centered texts.
constexpr int CenterX = 0x140;
constexpr float BoxLeft = 213.0f;
// 0x630cc4..0x630da7: the yes/no dialogs' frame (CL9 milestone 6) from y = 100 with 3 rows of 40; 0xa3 puts it at
// y = 210 (0x630cc9..0x630cd3) and 0x9a has 4 rows (0x630d20..0x630d2c).
constexpr int YesNoBoxTop = 0x64;
constexpr int ServerTimeBoxTop = 0xd2;
constexpr int YesNoBoxRows = 3;
constexpr int ChaosCastleBoxRows = 4;
// 0x630477..0x6304d4: the yes/no dialogs, which 0x630cc4 draws (0x94 enters through 0x630cbd, without looking at
// 0xa3).
constexpr auto YesNoDialogs =
    std::to_array<std::int32_t>({0x94, Ui::ItemNameDialog, 0x98, Ui::MoneyTextDialog, Ui::ChaosCastleDialog,
                                 Ui::ServerTimeDialog, Ui::ItemNameWithLuckDialog, 0xa9, Ui::NoticeQuestionDialog});
// 0x630df1..0x630fbe: the two buttons with state 1 to 4, 0xf0 + state at (x + 213, y + 100, w, h).
constexpr std::int32_t YesNoLastButtonState = 4;
// 0x630e1f..0x630f53 and 0x630fdb..0x6310d5: 0xa8's three buttons, in bold, 0x646 at (x + 213, y + 100, w, h), and
// their text ("%s" of 1412 and 1903 in [EBP − 0x100], of 100 bytes; 229 as is for the third) at x + 0xed − cx / 2 and
// y + 100 + 4, with 0x6c8e5c at 0xff000000 and 0x6c8e64 at 0xff. The text color comes back, not the background's, and
// the bold stays. The third (0x7d36908) is drawn without looking at its state.
constexpr int LuckButtonTextX = 0xed;
constexpr int LuckButtonTextDrop = 4;
constexpr Render::PackedColor LuckButtonTextColor = Ui::KitColors::Black;
constexpr Render::PackedColor LuckButtonBackground{0xffu};
constexpr std::array<std::size_t, 2> LuckButtonTexts{1412, 1903};
constexpr std::size_t LuckThirdButtonText = Tables::Texts::CancelText;
constexpr std::size_t LuckButtonRoom = 100;
constexpr int LuckThirdZone = 2;
// 0x631412..0x631418 and 0x632637..0x632905: the lines start at x = 0x15e and y = top + 0xf + 0xf; with 0x78abb14 at
// 3, at x = 0x140 and y = top + 0xf, and at 4, at x = 0x140 and y = top + 0xf + 0x1e. 0x96 is not moved; 0x9a goes at
// x = 0x140 regardless of 0x78abb14 and 0xa3 at x = 0x145, unless 0x78abb14 moves it.
constexpr int YesNoTextDrop = 0xf;
constexpr int YesNoTextX = 0x15e;
constexpr int ServerTimeTextX = 0x145;
constexpr int LowerTextDrop = 0x1e;
constexpr int LowerYesNoTextY = YesNoBoxTop + YesNoTextDrop + LowerTextDrop;
// 0x632683..0x6328e3: the mix title, in bold and in (1, 1, 0), centered at y = top + 0xf + 10, with the sprintf of the
// kind's text (0x7d2dc98) in [EBP − 0x9c], of 100 bytes; the lines follow 0x22 lower, at 0x140.
constexpr int MixTitleDrop = 10;
constexpr int MixTitleRowsDrop = 0x22;
constexpr std::size_t MixTitleRoom = 100;
// What 0x632637 reads from 0x78abb14 (TradeState::warningKind).
constexpr std::int32_t RedFirstRowChoice = 1;
constexpr std::int32_t MixChoice = 2;
constexpr std::int32_t RaisedTextChoice = 3;
constexpr std::int32_t LoweredTextChoice = 4;
constexpr std::int32_t OnlyFirstRowBoldChoice = 6;
constexpr std::int32_t RedFourthRow = 3;
// 0x632a45..0x632aeb: 0xa9's lines (the jewel of bless, CL9 milestone 5).
constexpr std::int32_t BlessDialog = 0xa9;

// 0x6304da..0x6304ed and 0x471ae0 (CL9 milestone 7): the confirmation box 0x9c. The frame from y = 120 with one row of
// h + 40, h = (letter step + 2) · lines. The buttons, 52 × 16 at y = h + 140, hovered from y = h + 140 to h + 156
// (0x6b885c), compared on the x87 with the edges: with two, the yes at x 255 (0xff to 0x133) and the no at 330 (0x14a
// to 0x17e); with one, the yes at 295 (0x127 to 0x15b). The lines, centered (0x623690) from y = 0x87 every (step + 2).
constexpr std::int32_t ConfirmDialog = 0x9c;
constexpr std::int32_t ConfirmLineGap = 2;
constexpr int ConfirmEdgeTop = 120;
constexpr std::int32_t ConfirmRowsExtra = 0x28;
constexpr double ConfirmBoxTop = 120.0;
constexpr double ConfirmButtonTop = 20.0;
constexpr double ConfirmButtonBottom = 36.0;
constexpr float SmallButtonWidth = 52.0f;
constexpr float SmallButtonHeight = 16.0f;
constexpr float ConfirmYesX = 255.0f;
constexpr float ConfirmNoX = 330.0f;
constexpr float ConfirmOkX = 295.0f;
constexpr int ConfirmYesLeft = 0xff;
constexpr int ConfirmYesRight = 0x133;
constexpr int ConfirmNoLeft = 0x14a;
constexpr int ConfirmNoRight = 0x17e;
constexpr int ConfirmOkLeft = 0x127;
constexpr int ConfirmOkRight = 0x15b;
constexpr std::int32_t ConfirmTwoButtons = 2;
constexpr std::int32_t ConfirmOneButton = 1;
constexpr int ConfirmTextTop = 0x87;

// 0x6304f2..0x630813 (CL9 milestone 7): the personal shop's title or price. The frame from y = 100 with two rows; the
// OK (mouse in [0xff, 0x133] × [0xa0, 0xb0]) at (255, 160) and the cancel ([0x14a, 0x17e]) at (330, 160). Their texts
// (0x631d2f) go at y = 100 + 0xf: 1128 with the title and 1129 with the price (0x78aba60); with another mode, none.
constexpr std::int32_t ShopDialog = 0x91;
constexpr int ShopBoxTop = 100;
constexpr int ShopRows = 2;
constexpr float ShopButtonY = 160.0f;
constexpr float ShopOkX = 255.0f;
constexpr float ShopCancelX = 330.0f;
constexpr int ShopOkLeft = 0xff;
constexpr int ShopOkRight = 0x133;
constexpr int ShopCancelLeft = 0x14a;
constexpr int ShopCancelRight = 0x17e;
constexpr int ShopButtonTop = 0xa0;
constexpr int ShopButtonBottom = 0xb0;
constexpr int ShopTextY = 100 + 0xf;
constexpr std::int32_t ShopTitleMode = 1;
constexpr std::int32_t ShopPriceMode = 2;
constexpr std::size_t ShopTitleText = 1128;
constexpr std::size_t ShopPriceText = 1129;

// A sprintf into a stack buffer of 0x62db60: what does not fit overwrites the stack, so it stops.
Core::Expected<std::string, std::string> Fits(std::string text, std::size_t room, std::string_view where)
{
    if (text.size() >= room)
        return Core::Unexpected(std::format("{}: el sprintf escribe {} bytes en un buffer de {} y pisa la pila", where,
                                            text.size() + 1, room));
    return text;
}

int YesNoTopOf(std::int32_t id)
{
    return id == Ui::ServerTimeDialog ? ServerTimeBoxTop : YesNoBoxTop;
}

void AddCenteredRow(Fill& fill, int x, int y, std::string_view bytes, std::string_view kind)
{
    Ui::AddDialogRow(fill.context, fill.view.rows, {.x = x, .y = y, .kind = kind}, bytes);
}

// 0x630e1f..0x630f50 and 0x630fdb..0x6310d0: a 0xa8 button and its text; the text color comes back.
void AddTheLuckButton(Fill& fill, const Ui::DialogButton& button, int top, std::string_view text, int zone)
{
    Kernel::HudState& hud = fill.context.hud;
    hud.dcFont = Render::Text::FontKind::Bold;
    const Render::PackedColor saved = hud.textColors.text;
    hud.textColors.text = LuckButtonTextColor;
    hud.textColors.background = LuckButtonBackground;
    std::vector<Ui::DialogRowView> label;
    Ui::AddDialogRow(fill.context, label, {.x = button.x + LuckButtonTextX, .y = top + button.y + LuckButtonTextDrop},
                     text);
    hud.textColors.text = saved;
    fill.view.buttons.push_back({.art = "suerte",
                                 .state = "normal",
                                 .x = static_cast<float>(button.x) + BoxLeft,
                                 .y = static_cast<float>(button.y + top),
                                 .width = static_cast<float>(button.width),
                                 .height = static_cast<float>(button.height),
                                 .label = label.front().text,
                                 .labelRow = label.front(),
                                 .zone = zone});
}

void AddAYesNoButton(Fill& fill, const Ui::DialogButton& button, int top, bool noItem, int zone)
{
    fill.view.buttons.push_back({.art = button.state <= 2 ? "aceptar" : "cancelar",
                                 .state = button.state % 2 == 0 ? "encima" : "normal",
                                 .x = static_cast<float>(button.x) + BoxLeft,
                                 .y = static_cast<float>(button.y + top),
                                 .width = static_cast<float>(button.width),
                                 .height = static_cast<float>(button.height),
                                 .noItem = noItem,
                                 .zone = zone});
}

// 0x630df1..0x6310d5: the buttons with state 1 to 4; 0xa8's with their text, and then its third. In 0x9a, the yes
// without the item (the dword 0x78a59cc, +4 of 0x78a59c8, at 0xff) is tinted.
Core::Expected<void, std::string> FillTheYesNoButtons(Fill& fill, std::int32_t id)
{
    const int top = YesNoTopOf(id);
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    for (std::size_t index = 0; index < box.buttons.size(); ++index)
    {
        const Ui::DialogButton& button = box.buttons[index];
        if (button.state < 1 || button.state > YesNoLastButtonState)
            continue;
        if (id != Ui::ItemNameWithLuckDialog)
        {
            const bool noItem = id == Ui::ChaosCastleDialog && index == 0 &&
                                fill.states.items.dialogItem.scalar1Low == Items::NoDialogItem;
            AddAYesNoButton(fill, button, top, noItem, static_cast<int>(index));
            continue;
        }
        auto text = TextOf(fill, LuckButtonTexts[index]);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        auto written = Fits(Crt::Sprintf("%s", text.Value()), LuckButtonRoom, "0x630ed3");
        if (!written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        AddTheLuckButton(fill, button, top, written.Value(), static_cast<int>(index));
    }
    if (id != Ui::ItemNameWithLuckDialog)
        return {};
    auto third = TextOf(fill, LuckThirdButtonText);
    if (!third.HasValue())
        return Core::Unexpected(std::move(third).Error());
    AddTheLuckButton(fill, box.thirdButton, top, third.Value(), LuckThirdZone);
    return {};
}

// 0x632683..0x632877: the mix title, by kind (0x7d2dc98; ECX is the kind, or 0 if negative, and 7 with 0xb). Each text
// is a sprintf's format; 0x1c with a cape (0x7d2dc84) other than 3 or 4 leaves the buffer as it was on the stack, so
// it stops.
Core::Expected<std::string, std::string> TheMixTitle(const Fill& fill)
{
    const ChaosMix::ChaosMixState& mix = fill.states.chaosMix;
    const std::int32_t kind = mix.mixKind;
    const auto format = [&fill](std::size_t index) { return TextOf(fill, index); };
    std::size_t index = 0;
    switch (kind)
    {
    case 0xc:
        index = 618;
        break;
    case 0x16:
    case 0x17:
    {
        auto creative = format(664);
        if (!creative.HasValue())
            return Core::Unexpected(std::move(creative).Error());
        return Crt::Sprintf(creative.Value(), kind - 10);
    }
    case 0xf:
        index = 1413;
        break;
    case 0x10:
        index = 1414;
        break;
    case 0x11:
        index = 1415;
        break;
    case 0x19:
        index = 1921;
        break;
    case 0x1a:
        index = 1922;
        break;
    case 0x1b:
        index = 1923;
        break;
    case 0x1c:
    {
        // 0x6327bb..0x63280f: "%s(%s)" (0x6d6344 and 0x6d634c) with 1923 and 1924 (cape 3) or 1925 (cape 4).
        if (mix.mixCapeKind != 3 && mix.mixCapeKind != 4)
            return Core::Unexpected(std::format("0x6327eb: el título del 0x1c con la capa {} deja el buffer de la pila "
                                                "sin escribir",
                                                mix.mixCapeKind));
        auto first = format(1923);
        auto cape = format(mix.mixCapeKind == 3 ? 1924 : 1925);
        if (!first.HasValue())
            return Core::Unexpected(std::move(first).Error());
        if (!cape.HasValue())
            return Core::Unexpected(std::move(cape).Error());
        return Crt::Sprintf("%s(%s)", first.Value(), cape.Value());
    }
    case 0x18:
        index = 1172;
        break;
    default:
    {
        // 0x6326b9..0x6326cd and 0x63282c..0x632837: 601 + ECX up to 4 and 607 + ECX after (0xb, with 7, gives 614).
        const std::int32_t shown = kind == 0xb ? 7 : std::max(kind, 0);
        index = static_cast<std::size_t>(shown) + (shown <= 4 ? 601u : 607u);
        break;
    }
    }
    auto text = format(index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    return Crt::Sprintf(text.Value());
}

// 0x632922..0x6329bf: each line in the bold font and (1; 0.7; 0); with 0x78abb14 at 6, the first in red and the rest
// in the normal font and white; otherwise, the first in red with 1, the fourth in (1; 0.1; 0.1) with 3, and all in
// (0.9; 0.9; 1) with 2. The kind, with the row's font left in the DC.
std::string_view KindOfTheWarningRow(Fill& fill, std::int32_t choice, std::int32_t row)
{
    Kernel::HudState& hud = fill.context.hud;
    hud.dcFont = Render::Text::FontKind::Bold;
    if (choice == OnlyFirstRowBoldChoice)
    {
        if (row == 0)
            return "rojo";
        hud.dcFont = Render::Text::FontKind::Normal;
        return "normal";
    }
    if (choice == MixChoice)
        return "celeste";
    if (row == 0 && choice == RedFirstRowChoice)
        return "rojo";
    if (row == RedFourthRow && choice == RaisedTextChoice)
        return "alerta";
    return "naranja";
}

struct RowsStart
{
    int x = 0;
    int y = 0;
};

// Where the lines of 0x632637 start. With 0x78abb14 at 2, except in 0x96 and 0x9a, the mix title goes first.
Core::Expected<RowsStart, std::string> FillTheWarningHead(Fill& fill, std::int32_t id)
{
    const std::int32_t choice = fill.context.world.Trade().warningKind;
    const int top = YesNoTopOf(id) + YesNoTextDrop;
    const int y = top + YesNoTextDrop;
    if (id == Ui::ChaosCastleDialog)
        return RowsStart{CenterX, y};
    if (id == Ui::ItemNameDialog)
        return RowsStart{YesNoTextX, y};
    if (choice == MixChoice)
    {
        const int titleY = top + MixTitleDrop;
        fill.context.hud.dcFont = Render::Text::FontKind::Bold;
        fill.view.leftKind = "amarillo";
        auto title = TheMixTitle(fill);
        if (!title.HasValue())
            return Core::Unexpected(std::move(title).Error());
        auto written = Fits(std::move(title).Value(), MixTitleRoom, "0x632855");
        if (!written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        AddCenteredRow(fill, CenterX, titleY, written.Value(), "amarillo");
        fill.context.hud.dcFont = Render::Text::FontKind::Normal;
        return RowsStart{CenterX, titleY + MixTitleRowsDrop};
    }
    if (choice == RaisedTextChoice)
        return RowsStart{CenterX, top};
    if (choice == LoweredTextChoice)
        return RowsStart{CenterX, top + LowerTextDrop};
    return RowsStart{id == Ui::ServerTimeDialog ? ServerTimeTextX : YesNoTextX, y};
}

// 0x632637..0x632a2a: the lines of the yes/no dialogs, each centered on its x. It does not return to white or the
// normal font.
Core::Expected<void, std::string> FillTheWarningRows(Fill& fill, std::int32_t id)
{
    auto start = FillTheWarningHead(fill, id);
    if (!start.HasValue())
        return Core::Unexpected(std::move(start).Error());
    const std::int32_t choice = fill.context.world.Trade().warningKind;
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    int y = start.Value().y;
    for (std::int32_t row = 0; row < box.lineCount; ++row, y += Ui::DialogLineStep)
    {
        const std::string_view kind = KindOfTheWarningRow(fill, choice, row);
        fill.view.leftKind = kind;
        AddCenteredRow(fill, start.Value().x, y, Ui::DialogRow(box, static_cast<std::size_t>(row)), kind);
    }
    return {};
}

// 0x632a45..0x632aeb: 0xa9's lines, and at the end the normal font (without returning to white).
void FillTheBlessRows(Fill& fill)
{
    const Ui::DialogBoxState& box = fill.context.world.DialogBox();
    fill.context.hud.dcFont = Render::Text::FontKind::Bold;
    fill.view.leftKind = "amarillo";
    int y = LowerYesNoTextY;
    for (std::int32_t row = 0; row < box.lineCount; ++row, y += Ui::DialogLineStep)
        AddCenteredRow(fill, CenterX, y, Ui::DialogRow(box, static_cast<std::size_t>(row)), "amarillo");
    fill.context.hud.dcFont = Render::Text::FontKind::Normal;
}

Core::Expected<void, std::string> FillTheWarning(Fill& fill, std::int32_t id)
{
    Ui::DialogView& view = fill.view;
    view.kind = id == Ui::ItemNameWithLuckDialog ? "suerte" : "advertencia";
    view.frameTop = YesNoTopOf(id);
    view.frameRows = id == Ui::ChaosCastleDialog ? ChaosCastleBoxRows : YesNoBoxRows;
    if (auto filled = FillTheYesNoButtons(fill, id); !filled.HasValue())
        return filled;
    // 0x631432: the tail takes 0xaa to 0x632472, the boxes' text.
    if (id == Ui::NoticeQuestionDialog)
        return FillTheBoxText(fill, id);
    if (id == BlessDialog)
    {
        FillTheBlessRows(fill);
        return {};
    }
    return FillTheWarningRows(fill, id);
}

// The vtable + 0x30 with 0 (0x4682a0, the Windows focus) and + 0x14 (0x468320, which draws it with the focus) of the
// EDIT of [0x5763504], with its id in 0x5762ec0. 0x5eba70 builds the EDIT when opening 0x91.
Core::Expected<void, std::string> FillTheShopBox(Fill& fill)
{
    Ui::DialogView& view = fill.view;
    view.kind = "tienda";
    view.frameTop = ShopBoxTop;
    view.frameRows = ShopRows;
    Ui::ChatInputState& input = fill.context.world.ChatInput();
    Ui::OldEdit& edit = input.dialogEdit;
    // 0x4682f1..0x4682f7: the focus also leaves the EDIT's id (7) in 0x5762ec0, the list that takes the arrows.
    input.focus = Ui::ChatFocus::Dialog;
    fill.context.world.GameUi().focusedList = edit.base.id;
    FillTheField(fill, edit, true);
    const auto add = [&](std::string_view art, float x, int left, int right)
    {
        const Ui::Rect zone = ArtZoneOf(
            fill, art, -1,
            {.x = left, .y = ShopButtonTop, .width = right - left, .height = ShopButtonBottom - ShopButtonTop});
        view.buttons.push_back({.art = std::string(art),
                                .state = MouseInClosed(fill, zone) ? "encima" : "normal",
                                .x = x,
                                .y = ShopButtonY,
                                .width = SmallButtonWidth,
                                .height = SmallButtonHeight});
    };
    add("aceptar", ShopOkX, ShopOkLeft, ShopOkRight);
    add("cancelar", ShopCancelX, ShopCancelLeft, ShopCancelRight);
    const std::int32_t mode = fill.context.world.PersonalShop().dialogMode;
    if (mode != ShopTitleMode && mode != ShopPriceMode)
        return {};
    auto text = TextOf(fill, mode == ShopTitleMode ? ShopTitleText : ShopPriceText);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddCenteredRow(fill, CenterX, ShopTextY, text.Value(), "normal");
    return {};
}

// 0x471ae0 over 0x575d9d0 (0x471e80): sets 0x7d3a10c back to 0x9c, the frame, the buttons by kind (+4; with other
// than 1 or 2, none) and the lines (+8), each one copied with strcpy into a 0x80-byte stack buffer (0x4716e0 cuts
// them at 24). All without blend: 0x63140b sets the normal one later, and its switch has no 0x9c.
void FillTheConfirmBox(Fill& fill)
{
    Ui::DialogView& view = fill.view;
    // Not SetTheOpenDialog: written every frame, it is not an opening (counted, 0x9c would never follow a skin).
    fill.context.world.Dialogs().current = ConfirmDialog;
    const Social::ConfirmBoxState& box = fill.states.social.confirmBox;
    const std::int32_t step =
        Render::Text::FontStepFor(Render::ScreenLayout::For(fill.context.sprites.PixelScreen())) + ConfirmLineGap;
    const std::int32_t height = step * static_cast<std::int32_t>(box.lines.size());
    Ui::TakeTheConfirmRows(fill.context.world.Dialogs(), height);
    view.openings = fill.context.world.Dialogs().openings;
    view.kind = "confirmar";
    view.frameTop = ConfirmEdgeTop;
    view.frameHeight = height + ConfirmRowsExtra;
    // 0x471bea..0x471c2b: the buttons go from h + 140 to h + 156, compared on the x87.
    const double rowTop = static_cast<double>(height) + ConfirmBoxTop + ConfirmButtonTop;
    // h is whole, so the edges are too: rowTop + 16 is 0x471c2b's bottom.
    const auto add = [&](std::string_view art, float x, int left, int right)
    {
        const int zone = static_cast<int>(view.buttons.size());
        const Ui::Rect place = ArtZoneOf(fill, "boton", zone,
                                         {.x = left,
                                          .y = static_cast<int>(rowTop),
                                          .width = right - left,
                                          .height = static_cast<int>(ConfirmButtonBottom - ConfirmButtonTop)});
        view.buttons.push_back({.art = std::string(art),
                                .state = MouseInClosed(fill, place) ? "encima" : "normal",
                                .x = x,
                                .y = static_cast<float>(rowTop),
                                .width = SmallButtonWidth,
                                .height = SmallButtonHeight,
                                .zone = zone});
    };
    if (box.type == ConfirmTwoButtons)
    {
        add("aceptar", ConfirmYesX, ConfirmYesLeft, ConfirmYesRight);
        add("cancelar", ConfirmNoX, ConfirmNoLeft, ConfirmNoRight);
    }
    else if (box.type == ConfirmOneButton)
        add("aceptar", ConfirmOkX, ConfirmOkLeft, ConfirmOkRight);
    // 0x471dfa..0x471e74: 0x623690(0x140, (step + 2) · i + 0x87, line).
    int y = ConfirmTextTop;
    for (const std::string& line : box.lines)
    {
        AddCenteredRow(fill, CenterX, y, line, "normal");
        y += step;
    }
}
} // namespace

bool IsAQuestionDialog(std::int32_t id)
{
    return id == ShopDialog || id == ConfirmDialog || std::ranges::find(YesNoDialogs, id) != YesNoDialogs.end();
}

Core::Expected<void, std::string> FillTheQuestionDialog(Fill& fill, std::int32_t id)
{
    fill.view.layer = Ui::DialogLayer::Question;
    if (id == ShopDialog)
        return FillTheShopBox(fill);
    if (id == ConfirmDialog)
    {
        FillTheConfirmBox(fill);
        return {};
    }
    return FillTheWarning(fill, id);
}
} // namespace Client::Hud::Dialogs
