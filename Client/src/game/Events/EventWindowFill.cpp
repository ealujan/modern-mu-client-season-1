#include "Events/EventWindowFill.h"
#include "Events/EventWindowPlaces.h"

#include "Core/MixedText.h"
#include "Crt/OriginalFormat.h"
#include "Events/EventChipWindow.h"
#include "Events/EventNpcWindows.h"
#include "Events/EventsState.h"
#include "Kernel/ActorState.h"
#include "Kernel/CharacterClass.h"
#include "Kernel/MouseState.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/WorldState.h"
#include "Math/RoundedMath.h"
#include "Math/X87.h"
#include "Models/LogicalAccess.h"
#include "Monsters/NpcNames.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/TablesState.h"
#include "Tables/TextIndex.h"
#include "Ui/ChatInput.h"
#include "Ui/EditView.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/GameWindowDrawing.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/WindowZones.h"
#include "Ui/Widget.h"
#include "Kernel/WindowLayouts.h"
#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Events/EventWindowView.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Events
{
namespace
{
using Result = Core::Expected<void, std::string>;
using Math::F32;
using Math::Truncate;
using Render::Text::FontKind;
namespace Npc = EventNpcPlaces;
namespace Chip = EventChipPlaces;
namespace Drawing = Ui::WindowDrawing;

// 0x6ba4c8 and 0x6ba4f8: {minimum, maximum} of the six squares, and those of the Magic Gladiator and the Dark Lord.
using Npc::LevelRange;
constexpr std::array<LevelRange, Npc::SquareCount> SquareLevels{
    {{15, 130}, {131, 180}, {181, 230}, {231, 400}, {281, 330}, {331, 400}}};
constexpr std::array<LevelRange, Npc::SquareCount> SquareLevelsOfTheSecondClasses{
    {{15, 110}, {111, 160}, {161, 210}, {211, 400}, {261, 310}, {311, 400}}};
// 0x5f5c50 and 0x5f63a9: with a maximum over 10000, the text without a maximum.
constexpr std::int32_t OpenMaximum = 0x2710;

constexpr std::size_t SquareText = 645;
constexpr std::size_t OpenSquareText = 646;
constexpr std::size_t DevilSquareTitle = 39;
constexpr std::size_t FirstSquareStory = 670;
constexpr std::size_t BridgeText = 847;
constexpr std::size_t OpenBridgeText = 848;
constexpr std::size_t BloodCastleTitle = 846;
constexpr std::size_t BloodCastleStory = 832;
// [ebp-0x68] and [ebp-0xa8]: 64 bytes for the button's line.
constexpr std::size_t RowBuffer = 0x40;
// 0x5f64d2: 832 in at most 7 lines of under 26 bytes.
constexpr std::size_t StoryLines = 7;
constexpr std::size_t StoryLineBytes = 0x1a;

constexpr Render::Text::TextColors DevilSquareColors{.text = Render::PackedColor{0xc41432ffu},
                                                     .background = Render::PackedColor{0x101000u}};
constexpr Render::Text::TextColors BloodCastleColors{.text = Render::PackedColor{0xdcffdcbeu},
                                                     .background = Render::PackedColor{0x101000u}};
constexpr Render::Text::TextColors NpcTitleColors{.text = Render::PackedColor{0xffdcdcdcu},
                                                  .background = Render::PackedColor{0xff141414u}};
constexpr Render::Text::TextColors WhiteText{.text = Render::PackedColor{0xffffffffu}};

// ----- The chips' window.

constexpr std::uint16_t TitleNpc = 0xec;
// 0x5f6994..0x5f69c8: the EDIT, 150 × 14 at (ftol(x) + 10, y + 15), with filter 2.
constexpr std::int32_t SerialEditWidth = 0x96;
constexpr std::int32_t SerialEditHeight = 0xe;
constexpr std::int32_t SerialEditLeft = 0xa;
constexpr std::int32_t SerialEditTop = 0xf;
// 0x5f6dd4..0x5f6de7: sin(0x5767b88 · 0.01f) against 0.
constexpr float BlinkRate = 0.01f;

constexpr std::size_t MutoButtonText = 903;
constexpr std::size_t RenaButtonText = 243;
constexpr std::size_t StoneButtonText = 818;
constexpr std::array<std::size_t, 4> SerialTexts{893, 916, 917, 894};
constexpr std::size_t ConfirmText = 895;
constexpr std::size_t CloseHelpText = Tables::Texts::CloseText;
constexpr std::array<std::size_t, 4> RenaTexts{700, 701, 702, 703};
constexpr std::array<std::size_t, 4> StoneTexts{882, 883, 884, 885};
constexpr std::array<std::size_t, 4> SerialStoryTexts{891, 892, 897, 898};
constexpr std::array<std::size_t, 4> MutoTexts{900, 706, 901, 902};
constexpr std::array<std::size_t, 2> RenaLabels{245, 246};
constexpr std::array<std::size_t, 2> StoneLabels{819, 820};

constexpr Render::Text::TextColors TitleColors{.text = Render::PackedColor{0xfff0ff96u}};
constexpr Render::Text::TextColors BodyColors{.text = Render::PackedColor{0xffd2e6ffu}};
constexpr Render::Text::TextColors SerialNoteColors{.text = Render::PackedColor{0xff67bfdfu}};
constexpr Render::Text::TextColors HoveredConfirmColors{.text = Render::PackedColor{0xff697370u}};
constexpr Render::Text::TextColors SerialResultColors{.text = Render::PackedColor{0xff67d2ffu}};
constexpr Render::Text::TextColors CountColors{.text = Render::PackedColor{0xff0096d4u}};

bool SecondClass(std::uint8_t characterClass)
{
    const Kernel::CharacterClass kind = Kernel::BaseClassOf(characterClass);
    return kind == Kernel::CharacterClass::MagicGladiator || kind == Kernel::CharacterClass::DarkLord;
}

// left ≤ mouse < left + width and top ≤ mouse < top + height in the x87.
bool MouseInArea(const Ui::GameHudContext& context, float left, float top, float width, float height)
{
    const auto x = static_cast<double>(context.mouse.x);
    const auto y = static_cast<double>(context.mouse.y);
    return static_cast<double>(left) <= x && x < static_cast<double>(left) + static_cast<double>(width) &&
           static_cast<double>(top) <= y && y < static_cast<double>(top) + static_cast<double>(height);
}

// A row's button under the mouse, without an item on the cursor (0x7879fbc).
bool RowHovered(const Ui::GameHudContext& context, const Ui::Rect& row)
{
    return MouseInArea(context, static_cast<float>(row.x), static_cast<float>(row.y), static_cast<float>(row.width),
                       static_cast<float>(row.height)) &&
           context.world.Cursor().count == 0;
}

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// A Text.bmd text into the view, and the bytes for the measure the draw takes of it.
Core::Expected<std::string_view, std::string> DecodeInto(const Ui::GameHudContext& context, std::size_t index,
                                                         std::string_view where, std::string& view)
{
    auto text = TextOf(context, index, where);
    if (text.HasValue())
        view = Core::ReadMixed(text.Value());
    return text;
}

// 0x623690 without the drawing: the same measure.
void MeasureCentered(Ui::GameHudContext& context, std::string_view bytes)
{
    Drawing::KeepTheMeasure(context, bytes, 0);
}

// sprintf (0x69fd9b) of a Text.bmd text into the 64 stack bytes.
Core::Expected<std::string, std::string> RowText(const Ui::GameHudContext& context, std::size_t index,
                                                 std::span<const Crt::FormatArgument> arguments, std::string_view where)
{
    auto format = TextOf(context, index, where);
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    auto text = Crt::FormatOriginal(Crt::FormatFunction::Sprintf, format.Value(), arguments, where);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    if (Ui::PassesTheBuffer(context.texts, Core::LettersIn(text.Value()), RowBuffer))
        return Core::Unexpected(std::format("{}: \"{}\" ocupa {} bytes con su '\\0' y el buffer de la pila tiene {}",
                                            where, text.Value(), Core::LettersIn(text.Value()) + 1, RowBuffer));
    return text;
}

// A button's line: 646 (or 848) without the maximum if it is over 10000, or 645 (847) with both.
Core::Expected<std::string, std::string> ButtonText(const Ui::GameHudContext& context, std::size_t text,
                                                    std::size_t openText, std::int32_t number, const LevelRange& levels,
                                                    std::string_view where)
{
    if (levels[1] > OpenMaximum)
    {
        const std::array<Crt::FormatArgument, 2> arguments{number, levels[0]};
        return RowText(context, openText, arguments, where);
    }
    const std::array<Crt::FormatArgument, 3> arguments{number, levels[0], levels[1]};
    return RowText(context, text, arguments, where);
}

// A row with its text centered in its box (0x554180 with mode 2), and the measure the draw leaves.
void AddTheRow(Ui::GameHudContext& context, EventNpcView& view, std::string_view kind, bool open,
               std::string_view bytes, std::uint32_t design)
{
    const std::int32_t box = Drawing::BoxWidth(context, design);
    view.rows.push_back({.text = Drawing::CenteredText(context, bytes, box), .kind = std::string(kind), .open = open});
    Drawing::KeepTheMeasure(context, bytes, box);
}

// 0x5f5cf9..0x5f5d52 and 0x5f6444..0x5f649d: the title in 0xffdcdcdc over 0xff141414, then the normal font and white
// text over 0.
Result FillTheNpcTitle(Ui::GameHudContext& context, std::size_t index, std::string_view where, EventNpcView& view)
{
    context.hud.textColors = NpcTitleColors;
    auto title = DecodeInto(context, index, where, view.title);
    if (!title.HasValue())
        return Core::Unexpected(std::move(title).Error());
    Drawing::KeepTheMeasure(context, title.Value(), Drawing::BoxWidth(context, Npc::TitleBox));
    Drawing::SelectFont(context, FontKind::Normal);
    context.hud.textColors = WhiteText;
    return {};
}

void AddTheStory(Ui::GameHudContext& context, EventNpcView& view, std::string_view bytes)
{
    view.story.push_back(Core::ReadMixed(bytes));
    Drawing::KeepTheMeasure(context, bytes, Drawing::BoxWidth(context, Npc::StoryBox));
}

// 0x5f6646..0x5f6865's and 0x5f6a43..0x5f6adf's pressed button: the normal font and, with the release, the click and
// the button cleared (0x5f6696..0x5f66d2, 0x5f677a..0x5f67b5 and 0x5f6aa4..0x5f6adf).
void PressTheButton(Ui::GameHudContext& context)
{
    Drawing::SelectFont(context, FontKind::Normal);
    Kernel::MouseState& mouse = context.world.Mouse();
    if (!mouse.releasedClick)
        return;
    mouse.pendingClick = false;
    mouse.leftHeld = false;
}

// A Text.bmd text centered where the draw centers it.
Result DecodeAndMeasureCentered(Ui::GameHudContext& context, std::size_t index, std::string_view where,
                                std::string& view)
{
    auto text = DecodeInto(context, index, where, view);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    MeasureCentered(context, text.Value());
    return {};
}

bool MouseInBox(const Ui::GameHudContext& context, const Ui::Rect& box)
{
    return MouseInArea(context, static_cast<float>(box.x), static_cast<float>(box.y), static_cast<float>(box.width),
                       static_cast<float>(box.height));
}

const Ui::OpenWindowZones& ChipZones(const EventsState& events)
{
    return events.windowZones[static_cast<std::size_t>(EventWindowLayer::Chips)];
}

// 0x5f6646..0x5f6865: window 4's button, or the others' except 3.
Result FillTheTopButton(Ui::GameHudContext& context, const EventsState& events, std::int32_t window, std::int32_t items,
                        EventChipView& view)
{
    const bool click = context.world.Mouse().pendingClick;
    const bool muto = window == MutoNumberWindow;
    view.button = "normal";
    if (MouseInBox(context, ChipButtonBox(ChipZones(events), window)) && click)
    {
        PressTheButton(context);
        view.button = "apretado";
    }
    else if (!muto)
    {
        // 0x5f67b9..0x5f6804: in white and bold with items, in gray and normal without them.
        Drawing::SelectFont(context, items > 0 ? FontKind::Bold : FontKind::Normal);
        view.button = items > 0 ? "normal" : "sin-fichas";
    }
    if (muto)
        return DecodeAndMeasureCentered(context, MutoButtonText, "0x5f6705", view.buttonText);
    if (window != RenaChipWindow && window != StoneChipWindow)
        return {};
    return DecodeAndMeasureCentered(context, window == RenaChipWindow ? RenaButtonText : StoneButtonText, "0x5f6853",
                                    view.buttonText);
}

// 0x5f696d..0x5f69e3: with 0x6c7b8c at 1, the EDIT of [0x5763504], reconfigured every frame.
void FillTheSerialField(Ui::GameHudContext& context, std::int32_t left, std::int32_t top, EventChipView& view)
{
    Ui::ChatInputState& input = context.world.ChatInput();
    Ui::OldEdit& edit = input.dialogEdit;
    edit.base.state = Ui::ShownWindow;
    edit.filter = Ui::UppercaseLettersAndDigitsEdit;
    edit.backgroundColor = Render::PackedColor{};
    Ui::LimitTheEdit(edit, Chip::SerialLimit, context.arrowHeld);
    // 0x467f50: the width up to 0xee.
    edit.base.width = SerialEditWidth;
    edit.base.height = SerialEditHeight;
    edit.base.x = left + SerialEditLeft;
    edit.base.y = top + SerialEditTop;
    // 0x4682a0(0): the Windows focus and the EDIT's id (7) in 0x5762ec0, the list that takes the arrows.
    input.focus = Ui::ChatFocus::Dialog;
    context.world.GameUi().focusedList = edit.base.id;
    // The EDIT's vtable + 0x14, 0x468320, with the Windows focus on it.
    const Ui::OldWindowDrawContext drawing{.screen = context.canvas.area,
                                           .measure = context.measure,
                                           .dcFont = context.hud.dcFont,
                                           .textColors = context.hud.textColors,
                                           .arrowHeld = context.arrowHeld};
    view.field = Ui::ViewOfTheEdit(edit, true, drawing);
}

// 0x5f6a43..0x5f6b47: the confirm button, 40 lower.
Result FillTheConfirmButton(Ui::GameHudContext& context, const EventsState& events, EventChipView& view)
{
    view.confirm = "normal";
    if (MouseInBox(context, ConfirmBox(ChipZones(events), context.hud.inventoryY)))
    {
        if (context.world.Mouse().pendingClick)
        {
            PressTheButton(context);
            view.confirm = "apretado";
        }
        else
        {
            context.hud.textColors = HoveredConfirmColors;
            view.confirm = "encima";
        }
    }
    return DecodeAndMeasureCentered(context, ConfirmText, "0x5f6b28", view.confirmText);
}

// 0x5f6872..0x5f6b47: the serial number entry, with x = 450 + 35 and y = the corner + 250.
Result FillTheSerialEntry(Ui::GameHudContext& context, const EventsState& events, EventChipView& view)
{
    const float left = F32(static_cast<double>(Chip::SerialLeft) + static_cast<double>(Chip::SerialShift));
    const float top = F32(static_cast<double>(context.hud.inventoryY) + static_cast<double>(Chip::SerialTop));
    // 893; 916 and 917 in 0xff67bfdf; 894 in bold.
    for (std::size_t line = 0; line < SerialTexts.size(); ++line)
    {
        if (line == 1)
            context.hud.textColors = SerialNoteColors;
        if (line == 3)
            Drawing::SelectFont(context, FontKind::Bold);
        if (auto text = DecodeAndMeasureCentered(context, SerialTexts[line], "0x5f68a7", view.serialTexts[line]);
            !text.HasValue())
            return text;
    }
    Drawing::SelectFont(context, FontKind::Normal);
    // 0x5f6918: the frame's 0x6c8e5c, 0xfff0ff96.
    context.hud.textColors = TitleColors;
    FillTheSerialField(context, Truncate(left), Truncate(top), view);
    return FillTheConfirmButton(context, events, view);
}

// 0x5f65df: 0x554180 with 0x54ebb0(0xec), the name of NPC 236 in the NpcName(%s).txt table (0x7681eb8, loaded by
// 0x54e7f0, CL9 milestone 2). Without a record of that type, 0x54ebb0 gives NULL and 0x554180 draws nothing: it
// measures lstrlen(NULL), 0 characters, like the quests' title (0x41be9e).
void FillTheTitle(Ui::GameHudContext& context, const Tables::TablesState& tables, EventChipView& view)
{
    context.hud.textColors = TitleColors;
    const std::optional<std::string> title =
        Monsters::ShownNpcNameOf(tables.npcNames, TitleNpc, context.world.Encodings().data);
    if (!title)
    {
        Drawing::KeepTheMeasure(context, {}, 0);
        return;
    }
    view.title = *title;
    Drawing::KeepTheTitleMeasure(context, *title);
}

// 0x5f6b4c..0x5f6c66: the close button's help, with the mouse over it; then the normal font and 0xffd2e6ff over 0.
Result FillTheCloseHelp(Ui::GameHudContext& context, const EventsState& events, EventChipView& view)
{
    if (MouseInBox(context, CloseBox(ChipZones(events), {context.hud.inventoryX, context.hud.inventoryY})))
    {
        if (auto help = DecodeInto(context, CloseHelpText, "0x5f6c25", view.closeHelp.text); !help.HasValue())
            return Core::Unexpected(std::move(help).Error());
        view.closeHelp.shown = true;
        Drawing::LeaveTheCloseHelp(context);
    }
    Drawing::SelectFont(context, FontKind::Normal);
    context.hud.textColors = BodyColors;
    return {};
}

// 0x5f6d7e..0x5f6e55: the 9D result (0x78ab078) if its first byte is not that of 0x78abb84 (.bss at 0): a black bold
// shadow and the text in 0xff67d2ff, in gray or white by the sign of sin(clock · 0.01f).
void FillTheSerialResult(Ui::GameHudContext& context, const EventsState& events, EventChipView& view)
{
    std::string text;
    for (const std::byte letter : events.serial)
    {
        if (letter == std::byte{0})
            break;
        text.push_back(static_cast<char>(letter));
    }
    if (text.empty())
        return;
    view.result = Core::ReadMixed(text);
    Drawing::SelectFont(context, FontKind::Bold);
    MeasureCentered(context, text);
    const double wave = Math::RoundedSin(static_cast<double>(context.worldClock) * static_cast<double>(BlinkRate));
    view.resultKind = wave < 0.0 ? "claro" : "apagado";
    context.hud.textColors = SerialResultColors;
    MeasureCentered(context, text);
    Drawing::SelectFont(context, FontKind::Normal);
    context.hud.textColors = TitleColors;
}

const std::array<std::size_t, 4>* TypeTextsOf(std::int32_t window)
{
    switch (window)
    {
    case RenaChipWindow:
        return &RenaTexts;
    case StoneChipWindow:
        return &StoneTexts;
    case SerialNumberWindow:
        return &SerialStoryTexts;
    case MutoNumberWindow:
        return &MutoTexts;
    default:
        return nullptr;
    }
}

// 0x5f6c6c..0x5f6eb0: the type's four texts and, with 3, the result.
Result FillTheTypeTexts(Ui::GameHudContext& context, const EventsState& events, std::int32_t window,
                        EventChipView& view)
{
    const std::array<std::size_t, 4>* texts = TypeTextsOf(window);
    if (texts == nullptr)
        return {};
    for (const std::size_t index : *texts)
    {
        std::string line;
        if (auto text = DecodeAndMeasureCentered(context, index, "0x5f6cbf", line); !text.HasValue())
            return text;
        view.texts.push_back(std::move(line));
    }
    if (window == SerialNumberWindow)
        FillTheSerialResult(context, events, view);
    return {};
}

// 0x5f6ec8..0x5f7047: the label of 1 or 2 in bold and, except with 3, the count with "x%d" in the big font.
Result FillTheCount(Ui::GameHudContext& context, std::int32_t window, std::size_t count, std::int32_t number,
                    EventChipView& view)
{
    Drawing::SelectFont(context, FontKind::Bold);
    if (window == RenaChipWindow || window == StoneChipWindow)
    {
        const std::size_t label = (window == RenaChipWindow ? RenaLabels : StoneLabels)[count];
        std::string line;
        auto text = DecodeInto(context, label, "0x5f6ef9", line);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        Drawing::KeepTheMeasure(context, text.Value(), 0);
        view.texts.push_back(std::move(line));
    }
    if (window == SerialNumberWindow)
        return {};
    Drawing::SelectFont(context, FontKind::BigBold);
    context.hud.textColors = CountColors;
    // 0x5f6f4a: the table at 0x5f7078 (and 0x5f708c) only draws with 1, 2, 4 and 5.
    if (window == RenaChipWindow || window == StoneChipWindow || window == MutoNumberWindow || window == FifthWindow)
    {
        view.counts[count] = "x" + std::to_string(number);
        Drawing::KeepTheMeasure(context, view.counts[count], 0);
    }
    return {};
}

std::string_view TypeOf(std::int32_t window)
{
    switch (window)
    {
    case RenaChipWindow:
        return "rena";
    case StoneChipWindow:
        return "piedra";
    case SerialNumberWindow:
        return "serie";
    case MutoNumberWindow:
        return "muto";
    default:
        return "fondo";
    }
}
} // namespace

void WriteTheNpcCorner(Ui::GameUiState& ui, const Kernel::LayoutBox& window)
{
    ui.npcWindowX = window.left;
    ui.npcWindowY = window.top;
}

Ui::Rect EventRowBox(const Ui::OpenWindowZones& zones, EventWindowLayer layer, std::size_t row)
{
    const bool square = layer == EventWindowLayer::DevilSquare;
    const double first = square ? Npc::SquareTop : Npc::BridgeTop;
    const double step = square ? Npc::SquareStep : Npc::BridgeStep;
    const float height = square ? Npc::SquareHeight : Npc::BridgeHeight;
    const Ui::Rect original{
        .x = Npc::WindowLeft + static_cast<int>(Npc::ButtonLeft),
        .y = Npc::WindowTop + static_cast<int>(first + step * static_cast<double>(row)),
        .width = static_cast<int>(Npc::ButtonWidth),
        .height = static_cast<int>(height),
    };
    return Ui::ZoneOr(zones, square ? "cuadro" : "puente", static_cast<int>(row), original);
}

Ui::Rect ChipWindowBox(const Ui::OpenWindowZones& zones)
{
    return Ui::ZoneOr(zones, "ventana", -1,
                      Ui::Rect{.x = Chip::WindowLeft,
                               .y = Chip::WindowTop,
                               .width = Chip::WindowRight - Chip::WindowLeft,
                               .height = Chip::WindowBottom - Chip::WindowTop});
}

Ui::Rect ChipButtonBox(const Ui::OpenWindowZones& zones, std::int32_t window)
{
    const bool muto = window == MutoNumberWindow;
    return Ui::ZoneOr(zones, "boton", -1,
                      Ui::Rect{.x = Chip::ButtonLeft,
                               .y = muto ? Chip::MutoButtonTop : Chip::ChipButtonTop,
                               .width = Chip::ButtonWidth,
                               .height = muto ? Chip::MutoButtonHeight : Chip::ChipButtonHeight});
}

Ui::Rect ConfirmBox(const Ui::OpenWindowZones& zones, std::int32_t inventoryY)
{
    // 0x5e6cb8: at (ftol(0x1c2 + 35), ftol(corner + 290)), 120 x 22.
    const float left = F32(static_cast<double>(Chip::SerialLeft) + static_cast<double>(Chip::SerialShift));
    const float top = F32(static_cast<double>(inventoryY) + static_cast<double>(Chip::ConfirmStepTop));
    return Ui::ZoneOr(
        zones, "confirmar", -1,
        Ui::Rect{
            .x = Truncate(left), .y = Truncate(top), .width = Chip::ButtonWidth, .height = Chip::ChipButtonHeight});
}

Ui::Rect CloseBox(const Ui::OpenWindowZones& zones, Ui::Point inventory)
{
    return Ui::ZoneOr(zones, "cerrar", -1,
                      Ui::Rect{.x = inventory.x + Chip::CloseLeft,
                               .y = inventory.y + Chip::CloseTop,
                               .width = Chip::CloseSize,
                               .height = Chip::CloseSize});
}

Ui::Point ChipItemPlace(const Ui::OpenWindowZones& zones, int item)
{
    const Ui::Rect box = Ui::ZoneOr(
        zones, "objeto", item,
        Ui::Rect{.x = Chip::ItemLeft, .y = Chip::ItemTops.at(static_cast<std::size_t>(item)), .width = 0, .height = 0});
    return {box.x, box.y};
}

// 0x5f5916..0x5f5de6.
Result FillTheDevilSquare(Ui::GameHudContext& context, EventsState& events, EventNpcView& view)
{
    view = {};
    WriteTheNpcCorner(context.world.GameUi(), context.world.GameUi().npcLayouts.devilSquare.window);
    context.hud.textColors = DevilSquareColors;
    Drawing::SelectFont(context, FontKind::Bold);
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::DevilSquare)];
    for (std::size_t square = 0; square < Npc::SquareCount; ++square)
    {
        const bool hovered = RowHovered(context, EventRowBox(zones, EventWindowLayer::DevilSquare, square));
        // 0x5f5a3f..0x5f5b2a: the table's levels and, with the own record open, those of class 3 or 4.
        LevelRange levels = SquareLevels[square];
        bool open = false;
        {
            const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
            if (SecondClass(context.world.OwnCharacter().characterClass))
                levels = SquareLevelsOfTheSecondClasses[square];
            const std::int32_t level = context.world.OwnCharacter().level;
            open = level >= levels[0] && level <= levels[1];
        }
        events.devilSquareLevels[square] = levels;
        auto text =
            ButtonText(context, SquareText, OpenSquareText, static_cast<std::int32_t>(square) + 1, levels, "0x5f5c8a");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        AddTheRow(context, view, hovered ? "encima" : "normal", open, text.Value(), Npc::SquareBox);
    }
    if (auto title = FillTheNpcTitle(context, DevilSquareTitle, "0x5f5d52", view); !title.HasValue())
        return title;
    // 0x5f5d8a..0x5f5dd9: 670 to 675 at (x + 0x1e, y + 0x41), in steps of 20.
    for (std::size_t line = 0; line < Npc::SquareCount; ++line)
    {
        auto story = TextOf(context, FirstSquareStory + line, "0x5f5dc2");
        if (!story.HasValue())
            return Core::Unexpected(std::move(story).Error());
        AddTheStory(context, view, story.Value());
    }
    return {};
}

// 0x5f5e01..0x5f653f.
Result FillTheBloodCastle(Ui::GameHudContext& context, const EventsState& events, EventNpcView& view)
{
    view = {};
    WriteTheNpcCorner(context.world.GameUi(), context.world.GameUi().npcLayouts.bloodCastle.window);
    context.hud.textColors = BloodCastleColors;
    Drawing::SelectFont(context, FontKind::Bold);
    const Ui::OpenWindowZones& zones = events.windowZones[static_cast<std::size_t>(EventWindowLayer::BloodCastle)];
    for (std::size_t bridge = 0; bridge < Npc::BridgeCount; ++bridge)
    {
        // 0x5f5e68..0x5f5e98: the table by the hero's class (+0x1d4), and the own record's level (+0xe).
        const Kernel::ActorState& hero = context.world.Hero();
        const LevelRange& levels =
            Npc::BridgeLevels[bridge + (SecondClass(hero.characterClass) ? Npc::BridgeCount : 0)];
        bool open = true;
        {
            const Models::LogicalAccess own(context.ownRecordDepth, context.random, Models::OwnRecordCloseRandoms);
            const std::int32_t level = context.world.OwnCharacter().level;
            if (level > levels[1] || level < levels[0])
                open = false;
        }
        const Ui::Rect row = EventRowBox(zones, EventWindowLayer::BloodCastle, bridge);
        const std::string_view kind = !open ? "cerrada" : RowHovered(context, row) ? "encima" : "normal";
        auto text =
            ButtonText(context, BridgeText, OpenBridgeText, static_cast<std::int32_t>(bridge) + 1, levels, "0x5f63e5");
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        AddTheRow(context, view, kind, open, text.Value(), Npc::TitleBox);
    }
    if (auto title = FillTheNpcTitle(context, BloodCastleTitle, "0x5f649d", view); !title.HasValue())
        return title;
    auto story = TextOf(context, BloodCastleStory, "0x5f64e2");
    if (!story.HasValue())
        return Core::Unexpected(std::move(story).Error());
    for (const std::string& line : Ui::SplitIntoLines(story.Value(), StoryLines, StoryLineBytes))
        AddTheStory(context, view, line);
    return {};
}

// 0x5f6550.
Result FillTheChips(Ui::GameHudContext& context, const EventsState& events, EventChipView& view)
{
    view = {};
    if (context.tables == nullptr)
        return Core::Unexpected(std::string("0x5f65df: el título de la ventana necesita las tablas de nombres"));
    const std::int32_t window = context.world.Panels().field78abb00;
    context.hud.inventoryX = Chip::WindowLeft;
    context.hud.inventoryY = Chip::WindowTop;
    view.x = Chip::WindowLeft;
    view.y = Chip::WindowTop;
    view.type = TypeOf(window);
    FillTheTitle(context, *context.tables, view);
    // 0x5f6609..0x5f661b: the count of 0x1c15, level 1 with window 2.
    const std::int32_t items = CountInventoryItems(context.world.Inventory(), Chip::ChipItem,
                                                   window == StoneChipWindow ? Chip::StoneLevel : 0);
    context.hud.textColors = BodyColors;
    if (auto button = window == SerialNumberWindow ? FillTheSerialEntry(context, events, view)
                                                   : FillTheTopButton(context, events, window, items, view);
        !button.HasValue())
        return button;
    if (auto help = FillTheCloseHelp(context, events, view); !help.HasValue())
        return help;
    if (auto texts = FillTheTypeTexts(context, events, window, view); !texts.HasValue())
        return texts;
    if (auto first = FillTheCount(context, window, 0, items, view); !first.HasValue())
        return first;
    context.hud.textColors = BodyColors;
    return FillTheCount(context, window, 1, context.world.Panels().field78abb04, view);
}
} // namespace Client::Events
