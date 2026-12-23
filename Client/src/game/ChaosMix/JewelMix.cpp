#include "ChaosMix/JewelMix.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/ChaosMix/JewelMix.h"
#include "Chat/GameMessages.h"
#include "Ui/GameUiContext.h"
#include "ChaosMix/JewelBundleList.h"
#include "ChaosMix/ChaosMixState.h"
#include "Kernel/OwnInventory.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/Widget.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/WindowSends.h"
#include "Kernel/ItemState.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Kernel/TradeState.h"
#include "Tables/TextIndex.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::ChaosMix
{
namespace
{
namespace Codes = Tables::ItemCodes;

// 0x41ed10(0x19, 0, 0) and 0x6c8dcc: the dialogs' button sound and the maximum of MouseUpdateTime.
constexpr Audio::SoundId DialogSound = Sound::ButtonClickSound;
constexpr std::int32_t DialogMouseUpdateTimeMax = 6;
// 0x6e5794: mix (the 0xa2) or unmix (the 0xa4).
constexpr std::int32_t MixMode = 0;
constexpr std::int32_t UnmixMode = 1;
constexpr std::int32_t ChoiceDialog = 0xa2;
constexpr std::int32_t UnmixDialog = 0xa4;
// 0x6284e5: the one that waits for the BC after the 0xa3's yes.
constexpr std::int32_t WaitingDialog = 0xa5;
// 0x6c62e0 and 0x6c62e1 unchosen.
constexpr std::uint8_t Unchosen = 0xff;
// 0x6c932e: the 0xa3's answers (0x6284b6 and 0x628490).
constexpr std::uint8_t YesAnswer = 1;
constexpr std::uint8_t NoAnswer = 2;

// 0x402bc0: the jewels and the bundles.
constexpr Tables::ItemCode BlessJewel = Codes::JewelOfBless;
constexpr Tables::ItemCode SoulJewel = Codes::JewelOfSoul;
constexpr Tables::ItemCode BlessBundle = Codes::JewelOfBlessPlus1;
constexpr Tables::ItemCode SoulBundle = Codes::JewelOfSoulPlus1;
constexpr std::uint8_t BlessKind = 0;
constexpr std::uint8_t SoulKind = 1;
// 0x402c61, 0x402cc9 and 0x402cdf: the reasons for a no.
constexpr std::uint8_t MissingJewels = 2;
constexpr std::uint8_t NoBundle = 4;
constexpr std::uint8_t OtherRefusal = 5;
// 0x402cb2: what it leaves when the mix is possible.
constexpr std::uint8_t Possible = 100;
// 0x402c7e: the bundle's cell, 0 to 0x3f.
constexpr std::int32_t BundleCells = 0x40;
// 0x402cf9 and 0x402d04..0x402d1a: the price, 1000000 to unmix and jewels · 5⁵ · 16 to mix.
constexpr std::int32_t UnmixPrice = 1000000;
constexpr std::int32_t PricePerJewel = 50000;
// 0x402b8c and 0x402b95: 0x402b70's error warnings (Text.bmd).
constexpr std::size_t MissingJewelsText = Tables::Texts::ItemsMissingToMixText;
constexpr std::size_t NoBundleText = 1818;
// 0x401f55: the bundle's cell becomes an inventory slot.
constexpr std::int32_t InventorySlotBase = 12;
// 0x402500: the BC 00's bundle, in tens.
constexpr std::int32_t JewelsPerBundle = 10;

// The bundles' jewels (0xa2): 10, 20 or 30.
constexpr std::array<std::uint8_t, 3> Counts{10, 20, 30};

// Where the dialog's document put a place of the mix, or the original's box of its step.
Ui::Rect BoxOf(const Ui::GameUiContext& context, const Ui::DialogPorts* ports, const Ui::DialogPlace& place)
{
    return Ui::DialogZoneOr(ports, context.world.Dialogs(), place);
}

// The mouse in the box, edges included.
bool Within(const Ui::GameUiContext& context, const Ui::Rect& box)
{
    return box.ContainsClosed({context.mouseX, context.mouseY});
}

// The boxes of a row of places, read before the first answer: an answer can open a dialog, whose boxes start over.
template <std::size_t Count>
std::array<Ui::Rect, Count> BoxesOf(const Ui::GameUiContext& context, const Ui::DialogPorts* ports,
                                    Ui::DialogPlace (*place)(int))
{
    std::array<Ui::Rect, Count> boxes{};
    for (std::size_t index = 0; index < Count; ++index)
        boxes[index] = BoxOf(context, ports, place(static_cast<int>(index)));
    return boxes;
}

void LeaveTheMouseTime(Kernel::WorldState& world)
{
    world.Mouse().updateTime = 0;
    world.Mouse().updateTimeMax = DialogMouseUpdateTimeMax;
}

// The waiting dialog becomes the open one (0x6236f0(0) and the MOVs of 0x625a49, 0x625cbc and 0x6284ce).
void CloseTheDialog(Ui::DialogState& dialogs)
{
    Ui::OpenTheWaitingDialog(dialogs);
}

// Opens `id` as 0x625a5f..0x625a97 and 0x6284e3 do: waiting if one is open.
void OpenAfter(Ui::DialogState& dialogs, std::int32_t id)
{
    if (dialogs.current != 0)
        dialogs.pending = id;
    else
        Ui::SetTheOpenDialog(dialogs, id);
}

// 0x402eb0: 0x402e10, the dialog closed and the C1 03 31 in the clear.
Core::Expected<void, std::string> CloseTheJewelMix(Kernel::WorldState& world, ChaosMixState& mix,
                                                   const JewelMixSender& send)
{
    ResetTheJewelMix(mix);
    Ui::PushDialog(world.Dialogs(), 0);
    return Ui::SendThrough(send, Protocol::Session::WriteWindowClose(), "0x402f91: el C1 03 31");
}

Core::Expected<void, std::string> CloseTheJewelMix(const Ui::GameUiContext& context, ChaosMixState& mix)
{
    return CloseTheJewelMix(context.world, mix, context.sendNpcWindow);
}

Core::Expected<void, std::string> ReturnToTheChoice(const Ui::GameUiContext& context, ChaosMixState& mix)
{
    return ReturnToTheJewelChoice(context.world, mix, context.sendNpcWindow);
}

// 0x402cf0
void PriceTheMix(ChaosMix::JewelMixState& jewels)
{
    if (jewels.mode != MixMode)
        jewels.price = UnmixPrice;
    else
        jewels.price = static_cast<std::int8_t>(jewels.count) * PricePerJewel;
}

// 0x402bc0: whether there is enough to mix. To mix it counts the jewels of the kind in the 64 cells, row by row, and
// it is enough once the count (a byte) reaches 0x6c62e1, signed; to unmix it checks the bundle in cell 0x6c62d8.
Core::Expected<bool, std::string> CheckTheJewels(const Kernel::WorldState& world, ChaosMix::JewelMixState& jewels)
{
    const auto& cells = world.Inventory().cells;
    jewels.field6e57a0 = 0;
    jewels.counted = 0;
    const auto possible = [&]
    {
        jewels.field6e57a0 = Possible;
        PriceTheMix(jewels);
        return true;
    };
    if (jewels.mode == MixMode)
    {
        const std::int32_t needed = static_cast<std::int8_t>(jewels.count);
        for (const Kernel::ItemState& cell : cells)
        {
            if ((Tables::ItemCode{cell.id} == SoulJewel && jewels.kind == SoulKind) ||
                (Tables::ItemCode{cell.id} == BlessJewel && jewels.kind == BlessKind))
                ++jewels.counted;
            if (jewels.counted == needed)
                return possible();
        }
        if (jewels.counted >= needed && jewels.count != Unchosen)
        {
            jewels.refusal = OtherRefusal;
            return false;
        }
        jewels.field6e57a0 = 0;
        jewels.refusal = MissingJewels;
        return false;
    }
    if (jewels.mode != UnmixMode)
    {
        jewels.refusal = OtherRefusal;
        return false;
    }
    // 0x402c74..0x402c81: −1 and from 0x40 on, no; another negative would read before the grid.
    if (jewels.cell < -1)
        return Core::Unexpected(std::format("0x402c83: la casilla {} lee antes del inventario", jewels.cell));
    if (jewels.cell != -1 && jewels.cell < BundleCells)
    {
        const Tables::ItemCode id{cells[static_cast<std::size_t>(jewels.cell)].id};
        if ((id == BlessBundle && jewels.kind == BlessKind) || (id == SoulBundle && jewels.kind == SoulKind))
        {
            jewels.counted = 1;
            return possible();
        }
    }
    jewels.refusal = NoBundle;
    jewels.field6e57a0 = 0;
    return false;
}

// 0x402b70: whether there is enough; if not, the warning (2 and 4) and 0x402e50's return.
Core::Expected<bool, std::string> AskForTheJewels(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                  Chat::ChatRuntime& chat)
{
    auto enough = CheckTheJewels(context.world, mix.jewels);
    if (!enough.HasValue() || enough.Value())
        return enough;
    const std::uint8_t refusal = mix.jewels.refusal;
    if (refusal == MissingJewels || refusal == NoBundle)
    {
        const std::size_t index = refusal == MissingJewels ? MissingJewelsText : NoBundleText;
        const std::optional<std::string_view> text = Ui::TextAt(context.texts, index);
        if (!text)
            return Core::Unexpected(std::format("0x402b9f: sin el texto {} de Text.bmd", index));
        if (context.measure == nullptr)
            return Core::Unexpected(std::format("0x402b9f: el mensaje del texto {} sin medidor", index));
        // 0x555190(0x6e57a4, text, 2): the name is an empty .bss string.
        if (auto added = Chat::AddGameMessage(context.world, chat, *context.measure, context.screen, {}, *text,
                                              Ui::ErrorMessage);
            !added.HasValue())
            return Core::Unexpected(std::move(added).Error());
    }
    if (auto back = ReturnToTheChoice(context, mix); !back.HasValue())
        return Core::Unexpected(std::move(back).Error());
    return false;
}

// 0x4029e0: the BC, once and without a pending "no".
Core::Expected<void, std::string> SendTheJewelMix(const Ui::GameUiContext& context, ChaosMix::ChaosMixState& mix)
{
    ChaosMix::JewelMixState& jewels = mix.jewels;
    if (mix.field6e5798 == 1 || jewels.refusal != 0)
        return {};
    mix.field6e5798 = 1;
    if (jewels.mode == MixMode)
    {
        // 0x40276b..0x402794: the signed bundle / 10, toward zero, minus 1, in a byte.
        const auto bundle = static_cast<std::uint8_t>(static_cast<std::int8_t>(jewels.count) / JewelsPerBundle - 1);
        return Ui::SendToTheNpcWindow(context, Protocol::ChaosMix::WriteJewelMix(jewels.kind, bundle),
                                      "0x402500: el BC 00");
    }
    // 0x401f4e..0x401f5a: the cell stays as a slot in the global.
    jewels.cell += InventorySlotBase;
    return Ui::SendToTheNpcWindow(context,
                                  Protocol::ChaosMix::WriteJewelUnmix(jewels.kind,
                                                                      static_cast<std::uint8_t>(jewels.level),
                                                                      static_cast<std::uint8_t>(jewels.cell)),
                                  "0x401f30: el BC 01");
}

// 0x625cbc..0x625ce5: closes and opens the 0xa3 with its text.
Core::Expected<void, std::string> AskTheQuestion(const Ui::GameUiContext& context,
                                                 const ChaosMix::JewelMixState& jewels)
{
    CloseTheDialog(context.world.Dialogs());
    const Ui::DialogTextArguments arguments{.jewelMode = jewels.mode,
                                            .jewelKind = jewels.kind,
                                            .jewelCount = jewels.counted,
                                            .jewelLevel = jewels.level,
                                            .jewelPrice = jewels.price};
    if (auto opened = Ui::OpenTextDialog(context.world.DialogBox(), context.world.Dialogs(), context.texts, 0, 0,
                                         Ui::ServerTimeDialog, nullptr, &arguments);
        !opened.HasValue())
        return opened;
    LeaveTheMouseTime(context.world);
    return {};
}

// 0x402a10 and 0x402a20: 0x6e5660's list emptied (0x482f80) and filled, cell by cell, with the chosen jewel's
// bundles (0x181e with 0, 0x181f with 1) and their level (0x46e940).
void FillTheBundles(const Kernel::WorldState& world, ChaosMix::JewelMixState& jewels)
{
    ClearTheBundles(jewels.bundles);
    const auto& cells = world.Inventory().cells;
    for (std::size_t cell = 0; cell < cells.size(); ++cell)
    {
        const Tables::ItemCode id{cells[cell].id};
        if ((id != BlessBundle || jewels.kind != BlessKind) && (id != SoulBundle || jewels.kind != SoulKind))
            continue;
        AddTheBundle(jewels.bundles, static_cast<std::int32_t>(cell), LevelOf(cells[cell])); // 0x402a20
    }
}

// 0x402a90(cell, level): stores them in 0x6c62d8 and 0x6c62dc and asks with 0x402b70; if enough, closes and opens the
// 0xa3 with its text, like the 0xa2 (0x402aad..0x402acf).
Core::Expected<void, std::string> AskForTheBundle(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                  Chat::ChatRuntime& chat, std::int32_t cell, std::int32_t level)
{
    mix.jewels.cell = cell;
    mix.jewels.level = level;
    auto enough = AskForTheJewels(context, mix, chat);
    if (!enough.HasValue())
        return Core::Unexpected(std::move(enough).Error());
    if (!enough.Value())
        return {};
    return AskTheQuestion(context, mix.jewels);
}

Core::Expected<void, std::string> ChooseTheUnmixKind(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                     Chat::ChatRuntime& chat, const std::array<Ui::Rect, 2>& boxes)
{
    ChaosMix::JewelMixState& jewels = mix.jewels;
    bool& click = context.world.Mouse().pendingClick;
    // 0x625d0c: the click, read before the jewels (DL).
    const bool clicked = click;
    for (std::uint8_t kind = 0; kind < 2; ++kind)
    {
        if (!Within(context, boxes[kind]) || !clicked)
            continue;
        // 0x625d73..0x625dac.
        click = false;
        jewels.kind = kind;
        FillTheBundles(context.world, jewels);
        if (jewels.bundles.rows.empty())
        {
            const std::optional<std::string_view> text = Ui::TextAt(context.texts, NoBundleText);
            if (!text)
                return Core::Unexpected(std::format("0x625d9a: sin el texto {} de Text.bmd", NoBundleText));
            if (context.measure == nullptr)
                return Core::Unexpected(std::format("0x625da4: el mensaje del texto {} sin medidor", NoBundleText));
            // 0x555190(0x7d3a158, text, 2): the name is a .bss string only this PUSH reads (*inferred*: empty).
            if (auto added = Chat::AddGameMessage(context.world, chat, *context.measure, context.screen, {}, *text,
                                                  Ui::ErrorMessage);
                !added.HasValue())
                return Core::Unexpected(std::move(added).Error());
            if (auto back = ReturnToTheChoice(context, mix); !back.HasValue())
                return back;
        }
        break;
    }
    return {};
}
} // namespace

// 0x402e10: everything to its startup value.
void ResetTheJewelMix(ChaosMixState& mix)
{
    ChaosMix::JewelMixState& jewels = mix.jewels;
    jewels.mode = MixMode;
    mix.field6e5798 = 0;
    jewels.refusal = 0;
    jewels.kind = Unchosen;
    jewels.count = Unchosen;
    jewels.counted = 0;
    jewels.price = -1;
    jewels.field6e57a0 = 0;
    jewels.cell = -1;
    jewels.level = -1;
}

Core::Expected<void, std::string> ReturnToTheJewelChoice(Kernel::WorldState& world, ChaosMixState& mix,
                                                         const JewelMixSender& send)
{
    if (mix.field6e5798 == 1)
        mix.field6e5798 = 0;
    Ui::PushDialog(world.Dialogs(), 0);
    mix.jewels.refusal = 0;
    mix.jewels.kind = Unchosen;
    if (mix.jewels.mode == MixMode)
        Ui::PushDialog(world.Dialogs(), ChoiceDialog);
    else if (mix.jewels.mode == UnmixMode)
        Ui::PushDialog(world.Dialogs(), UnmixDialog);
    else
        return CloseTheJewelMix(world, mix, send);
    return {};
}

Core::Expected<void, std::string> StepTheJewelMenu(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                   const Ui::DialogPorts* ports)
{
    bool& click = context.world.Mouse().pendingClick;
    if (!click)
        return {};
    click = false;
    const std::array<Ui::Rect, 2> buttons = BoxesOf<2>(context, ports, &Ui::JewelMenuButton);
    const Ui::Rect close = BoxOf(context, ports, Ui::JewelMenuClose());
    for (std::size_t button = 0; button < buttons.size(); ++button)
    {
        if (!Within(context, buttons[button]))
            continue;
        // 0x625a49..0x625ab1.
        CloseTheDialog(context.world.Dialogs());
        OpenAfter(context.world.Dialogs(), button == 0 ? ChoiceDialog : UnmixDialog);
        mix.jewels.mode = button == 0 ? MixMode : UnmixMode;
        LeaveTheMouseTime(context.world);
        // A press belongs to one place: the first that holds it (season1's are apart).
        return {};
    }
    // 0x625abb..0x625b0d.
    if (Within(context, close))
        return CloseTheJewelMix(context, mix);
    return {};
}

Core::Expected<void, std::string> StepTheJewelChoice(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                     Chat::ChatRuntime& chat, const Ui::DialogPorts* ports)
{
    ChaosMix::JewelMixState& jewels = mix.jewels;
    bool& click = context.world.Mouse().pendingClick;
    if (!click)
        return {};
    click = false;
    const std::array<Ui::Rect, 2> kinds = BoxesOf<2>(context, ports, &Ui::JewelKindPress);
    const std::array<Ui::Rect, 3> bundles = BoxesOf<3>(context, ports, &Ui::JewelBundlePress);
    const Ui::Rect close = BoxOf(context, ports, Ui::JewelChoiceClose());
    // A press belongs to one place: the first that holds it (season1's are apart).
    for (std::size_t button = 0; button < kinds.size(); ++button)
    {
        // 0x625b59..0x625bbf: x from 245 + 80 · k, while the drawing places them from 235 + 90 · k (07 Q-C951).
        if (!Within(context, kinds[button]))
            continue;
        jewels.kind = button != 0 ? SoulKind : BlessKind;
        LeaveTheMouseTime(context.world);
        return {};
    }
    // 0x625bf9: with no jewel (a negative byte), the bundles are not checked.
    for (std::size_t count = 0; count < Counts.size() && static_cast<std::int8_t>(jewels.kind) >= 0; ++count)
    {
        if (!Within(context, bundles[count]))
            continue;
        // 0x625c83..0x625cef.
        jewels.count = Counts[count];
        auto enough = AskForTheJewels(context, mix, chat);
        if (!enough.HasValue())
            return Core::Unexpected(std::move(enough).Error());
        if (enough.Value())
            return AskTheQuestion(context, jewels);
        return {};
    }
    // 0x625c5f.
    if (Within(context, close))
        return CloseTheJewelMix(context, mix);
    return {};
}

namespace
{
// Where the unmix's buttons and its list are, read before the first answer.
struct UnmixBoxes
{
    std::array<Ui::Rect, 2> kinds{};
    Ui::Rect alone{};
    Ui::Rect ok{};
    Ui::Rect cancel{};
    Ui::Point list{};
};

UnmixBoxes UnmixBoxesOf(const Ui::GameUiContext& context, const ChaosMix::JewelBundleList& list,
                        const Ui::DialogPorts* ports)
{
    return {.kinds = BoxesOf<2>(context, ports, &Ui::UnmixKind),
            .alone = BoxOf(context, ports, Ui::UnmixCloseAlone()),
            .ok = BoxOf(context, ports, Ui::UnmixOk(list.height)),
            .cancel = BoxOf(context, ports, Ui::UnmixCancel(list.height)),
            .list = BundleListShift(ports, context.world.Dialogs(), list)};
}

// 0x625dbe: the list's step, on the mouse moved back by where the document put the list. The left double click on a
// row asks for its bundle from inside (0x46f297). Whether the mouse is over the list's frame.
Core::Expected<bool, std::string> StepTheBundles(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                 Chat::ChatRuntime& chat, Ui::Point shift)
{
    Ui::GameUiContext moved = context;
    moved.mouseX -= shift.x;
    moved.mouseY -= shift.y;
    const BundleListStep listed = StepTheBundleList(moved, mix.jewels.bundles);
    if (listed.asked)
    {
        if (auto asked =
                AskForTheBundle(context, mix, chat, listed.asked->cell, static_cast<std::int8_t>(listed.asked->level));
            !asked.HasValue())
            return Core::Unexpected(std::move(asked).Error());
    }
    return listed.over;
}
} // namespace

Core::Expected<void, std::string> StepTheJewelUnmix(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                    Chat::ChatRuntime& chat, const Ui::DialogPorts* ports)
{
    ChaosMix::JewelMixState& jewels = mix.jewels;
    bool& click = context.world.Mouse().pendingClick;
    const UnmixBoxes boxes = UnmixBoxesOf(context, jewels.bundles, ports);
    if (auto chosen = ChooseTheUnmixKind(context, mix, chat, boxes.kinds); !chosen.HasValue())
        return chosen;
    if (jewels.kind == Unchosen)
    {
        // 0x625f4d..0x625f96 and 0x625f1f..0x625f37: the cancel, without clearing the click (07 Q-C952).
        if (Within(context, boxes.alone) && click)
            return CloseTheJewelMix(context, mix);
        return {};
    }
    const auto overTheList = StepTheBundles(context, mix, chat, boxes.list);
    if (!overTheList.HasValue())
        return Core::Unexpected(overTheList.Error());
    // A press on the list is the list's, whatever a skin puts under it.
    if (overTheList.Value())
        return {};
    // 0x625dc3..0x625eb8: the OK, x in [234.5, 314.5] and y in [height + 0xf0 + 10, + 25]; the click (which it clears)
    // asks for the chosen one (vtable + 0x64) with its signed level (0x625ea7); without a chosen one, nothing.
    if (Within(context, boxes.ok) && click)
    {
        click = false;
        if (const std::optional<ChaosMix::JewelBundleList::Row> chosen = ChosenBundle(jewels.bundles))
        {
            if (auto asked = AskForTheBundle(context, mix, chat, chosen->cell, static_cast<std::int8_t>(chosen->level));
                !asked.HasValue())
                return asked;
        }
    }
    // 0x625ebe..0x625f37: the cancel, x in [324.5, 404.5]; the click (which it does not clear) closes everything.
    if (Within(context, boxes.cancel) && click)
        return CloseTheJewelMix(context, mix);
    return {};
}

Core::Expected<void, std::string> StepTheJewelResult(const Ui::GameUiContext& context, ChaosMixState& mix,
                                                     const Ui::DialogPorts* ports)
{
    bool& click = context.world.Mouse().pendingClick;
    if (!click)
        return {};
    click = false;
    if (!Within(context, BoxOf(context, ports, Ui::JewelResultOk())))
        return {};
    return ReturnToTheChoice(context, mix);
}

Core::Expected<void, std::string> AnswerTheJewelMix(const Ui::GameUiContext& context, ChaosMixState& mix, bool yes)
{
    context.world.Trade().warningByte = yes ? YesAnswer : NoAnswer;
    LeaveTheMouseTime(context.world);
    context.world.RequestSound(DialogSound); // (CL10)
    if (!yes)
        return ReturnToTheChoice(context, mix);
    CloseTheDialog(context.world.Dialogs());
    OpenAfter(context.world.Dialogs(), WaitingDialog);
    return SendTheJewelMix(context, mix);
}
} // namespace Client::ChaosMix
