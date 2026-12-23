#include "Hud/Dialogs/GameDialogFill.h"

#include "Hud/Dialogs/GameDialogFillParts.h"
#include "Actors/ActorName.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Core/Windows1252.h"
#include "Crt/SprintfFormat.h"
#include "Guild/GuildState.h"
#include "Hud/GameInventoryHud.h"
#include "Hud/ModuleStates.h"
#include "Kernel/ActorSearch.h"
#include "Kernel/ActorState.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/TradeState.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextLayout.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"
#include "Tables/TextIndex.h"
#include "Ui/ChatInput.h"
#include "Ui/Dialogs.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/EditView.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/KitColors.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Hud::Dialogs
{
namespace
{
// 0x62dba1 and 0x62db9b: the text colors (0x6c8e5c at −1 and 0x6c8e64 at 0).
constexpr Render::Text::TextColors DialogTextColors{.text = Render::PackedColor{0xffffffffu}};

// Half of 640: 0x554180's centered texts (0x140 − (cx · 640 / W) / 2).
constexpr int CenterX = 0x140;

// 0x62dbf0..0x62dcdc: the menu buttons, 0xf0 at (260, y, 120, height), and the mouse over them with x in
// (0x103, 0x17c) and y in [y, y + height). 0x62dbd6..0x62dbe9: 5 buttons in scene 5, from y = 60 every 30, 22 high.
constexpr float MenuButtonLeft = 260.0f;
constexpr float MenuButtonWidth = 120.0f;
constexpr int MenuHoverLeft = 0x103;
constexpr int MenuHoverRight = 0x17c;
constexpr int MenuButtons = 5;
constexpr int MenuFirstY = 60;
constexpr int MenuButtonStep = 30;
constexpr int MenuButtonHeight = 22;
// 0x62de0c..0x62df1a: the menu texts (Text.bmd) and their y, in the order they come out.
constexpr std::array<std::size_t, 5> MenuTexts{381, 382, 383, 385, 384};
constexpr std::array<int, 5> MenuTextYs{0x41, 0x5f, 0x7d, 0x9b, 0xb9};

// 0x630818..0x63084c and 0x63093e..0x6309cf: the generic OK, 70 × 21 at (284, 98), hovered with the mouse in
// [0x11c, 0x161] × [0x62, 0x76]. Its texts go from y = 60 + 0xf, or at 60 + 9 and 60 + 0x15 the two-line ones.
constexpr float OkX = 284.0f;
constexpr float OkY = 98.0f;
constexpr float OkWidth = 70.0f;
constexpr float OkHeight = 21.0f;
constexpr int OkLeft = 0x11c;
constexpr int OkRight = 0x161;
constexpr int OkTop = 0x62;
constexpr int OkBottom = 0x76;
constexpr int GenericTextTop = 60;
constexpr int GenericTextY = GenericTextTop + 0xf;
constexpr int GenericFirstRowY = GenericTextTop + 9;
constexpr int GenericSecondRowY = GenericTextTop + 0x15;

// 0x63140b..0x631d66: the Text.bmd texts of the generic OK dialogs that reach CL8, one or two lines, and the guild
// creation notices (CL9 milestone 8, from 0x654f80 and 0x655c10): the filtered name (0x72, 0x6314a3: 392 and 393),
// short (0x79, 0x63143f: 390), with a bad byte (0x7a, 0x631471: 391) and the empty mark (0x7e, 0x631f05: 426). Their
// frame and OK are the generic's (0x630818 and 0x63093e). 0x87 and 0x88 are opened by the warehouse password box
// (0x5e7d53, 0x5e7e83; CL9 milestone 6): the table 0x632bf0 takes them to 0x632290 and 0x6322c1, one line each. The
// zen notices (0x74, no zen, 0x631dc5; 0x75, the trade cap, 0x631df7) and the warehouse state ones of 83 (0x85, 0x86
// and 0x89: 0x63222e, 0x63225f and 0x6322f2) too, with one line: 0x631d66 and 0x631520 are the same x. 0x90 (99 with
// 1, 0x632441) draws like 0x8f, but its line is `fixed`, the .data string 0x6d6320.
struct GenericText
{
    std::int32_t id = 0;
    std::size_t first = 0;
    std::optional<std::size_t> second{};
    // Without Text.bmd: the line's bytes, from the .data of main.exe c32bbd5f.
    std::string_view fixed{};
};
// 0x6d6320: "서버 이전시 오류 발생 : 문의 바람" (a server migration error), in Korean (EUC-KR), as its bytes.
constexpr std::string_view ServerMoveErrorText =
    "\xbc\xad\xb9\xf6 \xc0\xcc\xc0\xfc\xbd\xc3 \xbf\xc0\xb7\xf9 \xb9\xdf\xbb\xfd : "
    "\xb9\xae\xc0\xc7 \xb9\xd9\xb6\xf7";
constexpr auto GenericTexts = std::to_array<GenericText>({
    {Ui::DisconnectDialog, 402, std::nullopt},
    {0x6f, 405, 406},
    {0x1a, 405, 406},
    {0x1c, 409, std::nullopt},
    {0x87, 442, std::nullopt},
    {0x88, 445, std::nullopt},
    {0x8f, 401, std::nullopt},
    {0x72, 392, 393},
    {0x79, 390, std::nullopt},
    {0x7a, 391, std::nullopt},
    {0x7e, 426, std::nullopt},
    {0x74, 423, std::nullopt},
    {0x75, 424, std::nullopt},
    {0x85, 440, std::nullopt},
    {0x86, 441, std::nullopt},
    {0x89, 401, std::nullopt},
    {0x90, 0, std::nullopt, ServerMoveErrorText},
});

// 0x6309d4..0x630aeb: the yes and the no of 0x7f, 0x76, 0x77 and 0x78, 70 × 21 at y 98: the yes, hovered with the
// mouse in [0xea, 0x130) × [0x62, 0x77), at x 234, and the no, with x in [0x14e, 0x194), at x 334.
constexpr float YesX = 234.0f;
constexpr float NoX = 334.0f;
constexpr int YesLeft = 0xea;
constexpr int YesRight = 0x12f;
constexpr int NoLeft = 0x14e;
constexpr int NoRight = 0x193;
constexpr std::int32_t PartyInviteDialog = 0x77;
constexpr std::int32_t TradeInviteDialog = 0x78;
// The trade's (0x5ece58) and the warehouse's (0x5ea15f) zen: the generic OK's frame and the EDIT of [0x5763504].
constexpr std::int32_t MoneyDialog = 0x73;
// 0x63086c..0x6308c3: 0x73's EDIT, +0x4c at 9 (digits only, 1, and the draw's black background, 8), the cap of 8 (the
// vtable + 0x3c), 0x46 × 0xe (+ 8) at (0x11b, 0x5f) (0x45a9d0).
constexpr std::int32_t MoneyEditFilter = 9;
constexpr std::size_t MoneyEditLimit = 8;
constexpr std::int32_t MoneyEditWidth = 0x46;
constexpr std::int32_t MoneyEditHeight = 0xe;
constexpr std::int32_t MoneyEditX = 0x11b;
constexpr std::int32_t MoneyEditY = 0x5f;
// 0x631c91..0x631d27: 0x73's text by 0x78abacc: 420 with 0, 421 with 1 and 422 with another, at y = 60 + 0xf.
constexpr std::size_t MoneyZeroText = 420;
constexpr std::size_t MoneyOneText = 421;
constexpr std::size_t MoneyOtherText = 422;
// 0x631e54 and 0x631bbb: the name's format (0x76dbbb4); 0x631ec0 and 0x631c49, 0x77's question (0x76dc3e8) and 0x78's
// (0x76dbce0). Each line comes from sprintf.
constexpr std::size_t InviterText = Tables::Texts::OnlyTheArgumentText;
constexpr std::size_t TradeQuestionText = 419;
constexpr std::size_t PartyQuestionText = 425;
// 0x631418: the lines go from [EBP − 0x20] + 0xf (75): 0x77 at 75 − 6 and 75 + 6; 0x78 at 75 − 11 and 75 + 11.
constexpr int InvitationRowY = GenericTextTop + 0xf;
constexpr int PartyRowStep = 6;
constexpr int TradeRowStep = 0xb;
// 0x63212a..0x6321f8: the war request (0x7f, CL9 milestone 8): 430 (0x76dc9c4) with the rival at 75 − 6 and 431
// (0x76dcaf0) without the war type (0x576796d at 0) or 432 (0x76dcc1c) with it, at 75 + 6.
constexpr std::int32_t WarRequestDialog = Ui::IgnoredOverChaosCastle;
constexpr std::size_t WarRequestText = 430;
constexpr std::size_t WarQuestionText = 431;
constexpr std::size_t TypedWarQuestionText = 432;
constexpr int WarRowStep = 6;

// 0x630af0..0x630cb8 (0x7d, CL9 milestone 8; also 0x71 and 0x95, from other waves): the number EDIT ([0x5763508])
// shown (+4(0)) with +0x4c at 9 (0x468477's black and digits only), the background at 0 (+0x44(0, 0, 0, 0)), cap 7
// (+0x3c), 0x46 × 0xe (+8) at (0xf3, 0x62) (0x45a9d0) and with the focus (+0x30(0)); the yes, hovered with the mouse
// in [0x143, 0x16b) × [0x62, 0x77), at x 323, and the no, with x in [0x175, 0x19d), at x 373, 40 × 21.
constexpr std::int32_t NumberDialog = 0x7d;
constexpr std::int32_t WarehouseNumberDialog = 0x95;
constexpr std::size_t WarehouseNumberFirstText = 443;
constexpr std::size_t WarehouseNumberSecondText = 444;
constexpr std::int32_t ShownField = 0;
constexpr std::int32_t NumberFieldFilter = 9;
constexpr std::size_t NumberFieldLimit = 7;
constexpr std::int32_t NumberFieldWidth = 0x46;
constexpr std::int32_t NumberFieldHeight = 0xe;
constexpr std::int32_t NumberFieldX = 0xf3;
constexpr std::int32_t NumberFieldY = 0x62;
constexpr float NarrowYesX = 323.0f;
constexpr float NarrowNoX = 373.0f;
constexpr float NarrowWidth = 40.0f;
constexpr int NarrowYesLeft = 0x143;
constexpr int NarrowYesRight = 0x16a;
constexpr int NarrowNoLeft = 0x175;
constexpr int NarrowNoRight = 0x19c;
// 0x631f36..0x631fbd: the text in red (0x6c8e5c = 0xff0000ff, which stays so) and 427 and 428 centered at 0x4b − 6
// and 0x4b + 6.
constexpr Render::PackedColor NumberTextColor = Ui::KitColors::Red;
constexpr std::size_t NumberFirstText = 427;
constexpr std::size_t NumberSecondText = 428;
constexpr int NumberRowStep = 6;

const GenericText* GenericTextOf(std::int32_t id)
{
    const auto found = std::ranges::find_if(GenericTexts, [id](const GenericText& entry) { return entry.id == id; });
    return found == GenericTexts.end() ? nullptr : &*found;
}

// Where the open dialog's document put a button's art, or the original's box of its mouse test.
Ui::Rect ArtZoneOf(const Fill& fill, std::string_view zone, int index, const Ui::Rect& original)
{
    return Ui::DialogZoneOr(fill.states.dialogs, fill.context.world.Dialogs(), zone, index, original);
}

// The buttons' mouse test: [x, x + width] × [y, y + height], the edges included.
bool MouseIn(const Fill& fill, std::string_view zone, int left, int top, int right, int bottom)
{
    const Ui::Rect box =
        ArtZoneOf(fill, zone, -1, {.x = left, .y = top, .width = right - left, .height = bottom - top});
    const Ui::Point mouse = fill.context.mouse;
    return box.x <= mouse.x && mouse.x <= box.x + box.width && box.y <= mouse.y && mouse.y <= box.y + box.height;
}

std::string FontNameOf(Render::Text::FontKind font)
{
    if (font == Render::Text::FontKind::Bold)
        return "bold";
    return font == Render::Text::FontKind::BigBold ? "bigbold" : "normal";
}

// A line that 0x554180 centers, in the DC's font and the colors of 0x6c8e5c: the game measures it (empty or not) and
// its size in 640 × 480 stays in 0x77f31b8 and 0x77f31bc.
void AddRow(Fill& fill, int y, std::string_view bytes)
{
    Kernel::HudState& hud = fill.context.hud;
    const Render::Text::TextExtent extent = fill.context.text.Measure(hud.dcFont, bytes);
    const Core::PixelSize screen = fill.context.sprites.Screen();
    hud.arrowsTextWidth = Render::Text::DesignX(extent.width, screen);
    hud.arrowsTextHeight = Render::Text::DesignY(extent.height, screen);
    fill.view.rows.push_back({.text = Core::DecodeWindows1252(bytes),
                              .x = CenterX,
                              .y = y,
                              .centered = true,
                              .font = FontNameOf(hud.dcFont),
                              .kind = hud.textColors.text == NumberTextColor ? "rojo" : "normal"});
}

Core::Expected<void, std::string> AddTextRow(Fill& fill, int y, std::size_t index)
{
    auto text = TextOf(fill, index);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    AddRow(fill, y, text.Value());
    return {};
}

void AddButton(Fill& fill, std::string_view art, bool hovered, float x, float y, float width, float height)
{
    fill.view.buttons.push_back({.art = std::string(art),
                                 .state = hovered ? "encima" : "normal",
                                 .x = x,
                                 .y = y,
                                 .width = width,
                                 .height = height});
}

// 0x62dbcf..0x62df1f
Core::Expected<void, std::string> FillTheEscapeMenu(Fill& fill)
{
    const Ui::Point mouse = fill.context.mouse;
    for (int button = 0; button < MenuButtons; ++button)
    {
        const int y = MenuFirstY + button * MenuButtonStep;
        // Open on both sides in x.
        const Ui::Rect box = ArtZoneOf(
            fill, "fila", button,
            {.x = MenuHoverLeft, .y = y, .width = MenuHoverRight - MenuHoverLeft, .height = MenuButtonHeight});
        const bool hovered =
            box.x < mouse.x && mouse.x < box.x + box.width && box.y <= mouse.y && mouse.y < box.y + box.height;
        AddButton(fill, "menu", hovered, MenuButtonLeft, static_cast<float>(y), MenuButtonWidth,
                  static_cast<float>(MenuButtonHeight));
    }
    for (std::size_t at = 0; at < MenuTexts.size(); ++at)
    {
        if (auto added = AddTextRow(fill, MenuTextYs[at], MenuTexts[at]); !added.HasValue())
            return added;
    }
    return {};
}

Core::Expected<void, std::string> FillTheGenericOk(Fill& fill, const GenericText& generic)
{
    AddButton(fill, "aceptar", MouseIn(fill, "aceptar", OkLeft, OkTop, OkRight, OkBottom), OkX, OkY, OkWidth, OkHeight);
    if (!generic.fixed.empty())
    {
        AddRow(fill, GenericTextY, generic.fixed);
        return {};
    }
    if (!generic.second)
        return AddTextRow(fill, GenericTextY, generic.first);
    if (auto added = AddTextRow(fill, GenericFirstRowY, generic.first); !added.HasValue())
        return added;
    return AddTextRow(fill, GenericSecondRowY, *generic.second);
}

// 0x6309d4..0x630aeb: the yes and the no.
void AddTheYesAndTheNo(Fill& fill)
{
    AddButton(fill, "aceptar", MouseIn(fill, "si", YesLeft, OkTop, YesRight, OkBottom), YesX, OkY, OkWidth, OkHeight);
    AddButton(fill, "cancelar", MouseIn(fill, "no", NoLeft, OkTop, NoRight, OkBottom), NoX, OkY, OkWidth, OkHeight);
}

// The trade partner's name (0x78aba1c, with its terminator), up to the first 0.
std::string_view TradeNameOf(const Kernel::TradeState& trade)
{
    const auto end = std::ranges::find(trade.otherName, std::byte{0});
    return {reinterpret_cast<const char*>(trade.otherName.data()),
            static_cast<std::size_t>(end - trade.otherName.begin())};
}

// 0x631e29..0x631f00 (0x77): sprintf(418, the inviter's +0x1d9 name) in whatever font is set and sprintf(425).
// 0x631bb0..0x631c8c (0x78): sprintf(418, 0x78aba1c) in the big bold font and sprintf(419) in the normal one. Centered.
Core::Expected<void, std::string> FillTheInvitation(Fill& fill, std::int32_t id)
{
    AddTheYesAndTheNo(fill);
    auto format = TextOf(fill, InviterText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    if (id == PartyInviteDialog)
    {
        const Kernel::WorldState& world = fill.context.world;
        const Kernel::ActorState& inviter =
            world.Actors()[Kernel::ActorWithKey(world, fill.context.world.Party().requestKey)];
        AddRow(fill, InvitationRowY - PartyRowStep, Crt::Sprintf(format.Value(), Actors::ChatNameOf(inviter)));
        auto question = TextOf(fill, PartyQuestionText);
        if (!question.HasValue())
            return Core::Unexpected(std::move(question).Error());
        AddRow(fill, InvitationRowY + PartyRowStep, Crt::Sprintf(question.Value()));
        return {};
    }
    fill.context.hud.dcFont = Render::Text::FontKind::BigBold;
    AddRow(fill, InvitationRowY - TradeRowStep, Crt::Sprintf(format.Value(), TradeNameOf(fill.context.world.Trade())));
    fill.context.hud.dcFont = Render::Text::FontKind::Normal;
    auto question = TextOf(fill, TradeQuestionText);
    if (!question.HasValue())
        return Core::Unexpected(std::move(question).Error());
    AddRow(fill, InvitationRowY + TradeRowStep, Crt::Sprintf(question.Value()));
    return {};
}

// 0x63212a..0x6321f8 (0x7f): sprintf(430, the rival of 0x5767804, up to its zero) and sprintf(431 or 432), in
// whatever font is set and centered.
Core::Expected<void, std::string> FillTheWarRequest(Fill& fill)
{
    AddTheYesAndTheNo(fill);
    auto format = TextOf(fill, WarRequestText);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    const Guild::GuildState& guild = fill.states.guild;
    const auto end = std::ranges::find(guild.rival, '\0');
    const std::string_view rival(guild.rival.data(), static_cast<std::size_t>(end - guild.rival.begin()));
    AddRow(fill, InvitationRowY - WarRowStep, Crt::Sprintf(format.Value(), rival));
    auto question = TextOf(fill, guild.warType == 0 ? WarQuestionText : TypedWarQuestionText);
    if (!question.HasValue())
        return Core::Unexpected(std::move(question).Error());
    AddRow(fill, InvitationRowY + WarRowStep, Crt::Sprintf(question.Value()));
    return {};
}

// 0x630818..0x63084c and 0x630af0..0x630cb8: the number EDIT and the narrow yes and no. Each frame sets the EDIT again
// and counts its drawings (+0x80, the cursor blink); with the focus, 0x5762ec0 keeps its id (0x4682a0). Its texts are
// red, which stays so.
Core::Expected<void, std::string> FillTheNumberBox(Fill& fill, std::int32_t id)
{
    Ui::ChatInputState& input = fill.context.world.ChatInput();
    Ui::OldEdit& field = input.numberField;
    Ui::ShowTheNumberField(input, ShownField);
    field.filter = NumberFieldFilter;
    field.backgroundColor = Render::PackedColor{};
    Ui::LimitTheEdit(field, NumberFieldLimit, fill.context.arrowHeld);
    field.base.width = NumberFieldWidth;
    field.base.height = NumberFieldHeight;
    field.base.x = NumberFieldX;
    field.base.y = NumberFieldY;
    Ui::FocusTheNumberField(input);
    if (input.focus == Ui::ChatFocus::NumberField)
        fill.context.world.GameUi().focusedList = field.base.id;
    FillTheField(fill, field, input.focus == Ui::ChatFocus::NumberField);
    AddButton(fill, "aceptar", MouseIn(fill, "si", NarrowYesLeft, OkTop, NarrowYesRight, OkBottom), NarrowYesX, OkY,
              NarrowWidth, OkHeight);
    AddButton(fill, "cancelar", MouseIn(fill, "no", NarrowNoLeft, OkTop, NarrowNoRight, OkBottom), NarrowNoX, OkY,
              NarrowWidth, OkHeight);
    fill.context.hud.textColors.text = NumberTextColor;
    const bool warehouse = id == WarehouseNumberDialog;
    if (auto added =
            AddTextRow(fill, InvitationRowY - NumberRowStep, warehouse ? WarehouseNumberFirstText : NumberFirstText);
        !added.HasValue())
        return added;
    return AddTextRow(fill, InvitationRowY + NumberRowStep, warehouse ? WarehouseNumberSecondText : NumberSecondText);
}

// 0x630818..0x6308c6 (0x73): the generic OK's frame, without the button, and with 0x6c7b8c at 1 (its .data value;
// with 0, 0x553ae0 at 0x6308cb, which is not reached) the EDIT of [0x5763504] rebuilt every frame, like the serial
// number's (0x5f696d) but without touching its colors: the vtable + 4 with 0 (shown), +0x4c at 9, + 0x3c with 8, + 8
// with (0x46, 0xe), 0x45a9d0(0x11b, 0x5f), + 0x30 with 0 and + 0x14. Then its text (0x631c91).
Core::Expected<void, std::string> FillTheMoneyBox(Fill& fill)
{
    Ui::ChatInputState& input = fill.context.world.ChatInput();
    Ui::OldEdit& edit = input.dialogEdit;
    edit.base.state = Ui::ShownWindow;
    edit.filter = MoneyEditFilter;
    Ui::LimitTheEdit(edit, MoneyEditLimit, fill.context.arrowHeld);
    edit.base.width = MoneyEditWidth;
    edit.base.height = MoneyEditHeight;
    edit.base.x = MoneyEditX;
    edit.base.y = MoneyEditY;
    // 0x4682f1..0x4682f7: the focus also leaves the EDIT's id (7) in 0x5762ec0, the list that takes the arrows.
    input.focus = Ui::ChatFocus::Dialog;
    fill.context.world.GameUi().focusedList = edit.base.id;
    FillTheField(fill, edit, true);
    const std::int32_t mark = fill.context.world.Trade().field78abacc;
    const std::size_t index = mark == 0 ? MoneyZeroText : mark == 1 ? MoneyOneText : MoneyOtherText;
    return AddTextRow(fill, GenericTextY, index);
}

Core::Expected<void, std::string> FillTheDialog(Fill& fill, std::int32_t id)
{
    Ui::DialogView& view = fill.view;
    if (id == Ui::EscapeMenuDialog)
    {
        view.layer = Ui::DialogLayer::Menu;
        view.kind = "menu";
        return FillTheEscapeMenu(fill);
    }
    if (const GenericText* generic = GenericTextOf(id))
    {
        view.kind = "aceptar";
        return FillTheGenericOk(fill, *generic);
    }
    if (id == NumberDialog || id == WarehouseNumberDialog)
    {
        view.kind = "numero";
        return FillTheNumberBox(fill, id);
    }
    if (id == MoneyDialog)
    {
        view.kind = "dinero";
        return FillTheMoneyBox(fill);
    }
    if (IsABoxDialog(id))
        return FillTheBoxDialog(fill, id);
    if (IsAQuestionDialog(id))
        return FillTheQuestionDialog(fill, id);
    view.kind = "si-no";
    if (id == WarRequestDialog)
        return FillTheWarRequest(fill);
    return FillTheInvitation(fill, id);
}
} // namespace

Core::Expected<std::string_view, std::string> TextOf(const Fill& fill, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(fill.context.texts, index);
    if (!text)
        return Core::Unexpected(std::format("0x62db60: sin el texto {} de Text.bmd", index));
    return *text;
}

// 0x468320's writes and what it draws of `edit`, left in the view: nothing of a hidden one.
void FillTheField(Fill& fill, Ui::OldEdit& edit, bool focused)
{
    if (edit.base.state == Ui::HiddenWindow)
        return;
    const Ui::OldWindowDrawContext drawing{.sprites = fill.context.sprites,
                                           .text = fill.context.text,
                                           .dcFont = fill.context.hud.dcFont,
                                           .textColors = fill.context.hud.textColors,
                                           .arrowHeld = fill.context.arrowHeld};
    fill.view.fieldShown = true;
    fill.view.field = Ui::ViewOfTheEdit(edit, focused, drawing);
    fill.view.fieldX = static_cast<float>(edit.base.x);
    fill.view.fieldY = static_cast<float>(edit.base.y);
    fill.view.fieldWidth = static_cast<float>(edit.base.width);
    fill.view.fieldHeight = static_cast<float>(edit.base.height);
    fill.view.fieldColor = edit.textColor;
    fill.view.fieldBackground = edit.backgroundColor;
}

bool FillsTheDialog(std::int32_t id)
{
    return id == 0 || id == Ui::EscapeMenuDialog || GenericTextOf(id) != nullptr || id == PartyInviteDialog ||
           id == TradeInviteDialog || id == WarRequestDialog || id == NumberDialog || id == WarehouseNumberDialog ||
           id == MoneyDialog || IsABoxDialog(id) || IsAQuestionDialog(id);
}

Core::Expected<void, std::string> FillTheOpenDialog(Ui::GameHudContext& context, const ModuleStates& states,
                                                    Ui::DialogView& view)
{
    // 0x62db60..0x62dba1: the normal font in the DC and the text colors.
    context.hud.dcFont = Render::Text::FontKind::Normal;
    context.hud.textColors = DialogTextColors;
    const std::int32_t id = context.world.Dialogs().current;
    view.openings = context.world.Dialogs().openings;
    if (id == 0 || !FillsTheDialog(id))
        return {};
    view.open = true;
    view.id = id;
    view.itemShown = DialogItemOf(id, context.world.Trade().warningKind) != DialogItemSource::None;
    Fill fill{.context = context, .states = states, .view = view};
    return FillTheDialog(fill, id);
}

Core::Expected<Ui::DialogView, std::string> FillTheGameDialogs(Ui::GameHudContext& context, const ModuleStates& states)
{
    Ui::DialogView view;
    if (auto filled = FillTheOpenDialog(context, states, view); !filled.HasValue())
        return Core::Unexpected(std::move(filled).Error());
    return view;
}
} // namespace Client::Hud::Dialogs
