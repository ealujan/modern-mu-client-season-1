#include "Hud/Dialogs/GameDialogSteps.h"

#include "Crt/Atoi.h"
#include "Core/Expected.h"
#include "Crt/CrtRandom.h"
#include "Hud/ModuleStates.h"
#include "Items/ItemsState.h"
#include "Protocol/FrontEnd/CharacterName.h"
#include "Social/SocialState.h"
#include "Tables/DialogTable.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/DialogAnswers.h"
#include "Protocol/Guild/Guild.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Protocol/Player/OptionData.h"
#include "Protocol/Party/Party.h"
#include "Protocol/Social/Trade.h"
#include "Models/LogicalAccess.h"
#include "Chat/GameMessages.h"
#include "Kernel/GuildBattle.h"
#include "Chat/GameChat.h"
#include "Tables/TablesState.h"
#include "Ui/GameUiContext.h"
#include "Guild/GuildWar.h"
#include "Guild/GuildState.h"
#include "Items/InventoryMoves.h"
#include "ChaosMix/JewelMix.h"
#include "Kernel/WarehouseLock.h"
#include "ChaosMix/ChaosMixState.h"
#include "Npc/NpcWindowSteps.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Items/OwnItemPlacement.h"
#include "PersonalShop/PersonalShopWindow.h"
#include "Kernel/PartyMembers.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatInput.h"
#include "Ui/ChatLog.h"
#include "Events/EventsState.h"
#include "Ui/Dialogs.h"
#include "Ui/DialogView.h"
#include "Ui/DialogZones.h"
#include "Ui/GameDialogs.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Tables/MacroFile.h"
#include "Ui/MessageArea.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Ui/WindowSends.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Chat/ChatRuntime.h"
#include "Kernel/QuickSlots.h"
#include "Kernel/TradeState.h"
#include "Kernel/GuildDirectory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
// 0x41ed10(0x19, 0, 0)
constexpr Audio::SoundId DialogSound = Sound::ButtonClickSound;
// 0x6c8dcc
constexpr std::int32_t DialogMouseUpdateTimeMax = 6;

// 0x62dac4: the table of the Esc menu's first four buttons; 4 goes straight to 0x6240a1.
constexpr std::int32_t ExitGameButton = 0;
constexpr std::int32_t AnotherServerButton = 1;
constexpr std::int32_t AnotherCharacterButton = 2;
constexpr std::int32_t OptionsButton = 3;
// 0x623f9c..0x623fb3, in scene 5.
constexpr std::int32_t EscapeMenuButtons = 5;
// 0x623fe8..0x62400d: x in [0x104, 0x17c) and y in [(6 + 3i) · 10, + 0x16).
constexpr std::int32_t EscapeMenuLeft = 0x104;
constexpr std::int32_t EscapeMenuRight = 0x17c;
constexpr std::int32_t EscapeMenuButtonHeight = 0x16;
// 0x624087: Text.bmd's 592 (0x76e879c), as an error (type 2).
constexpr std::size_t ChaosBoxOpenText = 592;

// 0x6263f7..0x626417
constexpr std::int32_t OkLeft = 0x11c;
constexpr std::int32_t OkRight = 0x162;
constexpr std::int32_t OkTop = 0x62;
constexpr std::int32_t OkBottom = 0x77;
// 0x6263f2: 0x73 does not look at the button, only Enter.
constexpr std::int32_t EnterOnlyDialog = 0x73;
// 0x626433..0x626451: the ones that close the game (SendMessageA with WM_DESTROY, 0x62828e).
constexpr std::array<std::int32_t, 4> QuittingDialogs{0x70, 0x6f, 0x1a, 0x1c};
// 0x62825c: the one that closes and calls 0x5e7aa0(6).
constexpr std::int32_t ReopeningDialog = 0x8f;
constexpr std::int32_t ReopenedKeypadMode = 6;
// 0x62843f..0x62845d: 0x98, another of those that only leave the answer in 0x6c932e (0x62a779).
constexpr std::int32_t ConfirmDialog = 0x98;
// 0x629c0e: the jewel of bless on 0x1a25 (CL9 milestone 5, 0x5d8324).
constexpr std::int32_t BlessDialog = 0xa9;
// 0x625910: 0x65aaf2 opens it when opening the chaos box.
constexpr std::int32_t ChaosMixModeDialog = 0x8e;
// 0x6259c6, 0x625b23 and 0x625f98
constexpr std::int32_t JewelMenuDialog = 0xa1;
constexpr std::int32_t JewelChoiceDialog = 0xa2;
constexpr std::int32_t JewelUnmixDialog = 0xa4;
constexpr std::int32_t JewelResultDialog = 0xa6;
// 0x625929..0x625986: 0x8e's two buttons (Ui::ChaosModePress).
constexpr std::int32_t MixModes = 2;
// 0x628b32..0x628b49: 0x96's yes opens 0xa8 with 0x633300(1, 0x76e, 0xa8).
constexpr std::int32_t LuckDialogLines = 1;
constexpr std::int32_t LuckDialogText = 0x76e;
// 0x628582..0x62858e: 0x9a's yes without the item (the dword 0x78a59cc at 0xff) does nothing.
using Items::NoDialogItem;
// 0x628702..0x628710: the item's level, (0x78a59cc >> 3) & 0xf.
constexpr unsigned ItemLevelShift = 3;
constexpr std::uint32_t ItemLevelMask = 0xf;
// 0x628bb2..0x628bd7: 0xa8's third button (or its Esc) chooses 2, which closes without the sound.
constexpr std::int32_t ThirdChoice = 2;
// 0x62a7f7..0x62c560: yes and no. Both buttons are 0x46 × 0x15 at y 0x62; with 0x7d and 0x95 (the yes) or 0x71, 0x7d
// and 0x95 (the no), 0x28 wide at another x.
constexpr std::int32_t PartyRequestDialog = 0x77;
// 0x62a878 and 0x62c567: dialog 0x7d (CL9 milestone 8), the master's number to kick a member, disband the guild or
// leave it (C1 53).
constexpr std::int32_t LeaveNumberDialog = 0x7d;
constexpr std::int32_t WarehouseNumberDialog = 0x95;
constexpr std::int32_t YesLeft = 0xea;
constexpr std::int32_t NoLeft = 0x14e;
constexpr std::int32_t NarrowYesLeft = 0x143;
constexpr std::int32_t NarrowNoLeft = 0x175;
constexpr std::int32_t YesNoWidth = 0x46;
constexpr std::int32_t NarrowWidth = 0x28;
constexpr std::int32_t YesNoTop = 0x62;
constexpr std::int32_t YesNoBottom = 0x77;
// 0x62c54c..0x62c560: the no table's cases (0x62db1c) that are not 0x77, 0x78 or 0x7d, with their range and whose
// they are (08 P-C363); the other ids go to the close (0x62d745). They arrive with the dialog that waits behind the yes
// of 0x77 or 0x78. 0x95 shares 0x7d's (0x62c567), but its step stops earlier.
struct OtherNoCase
{
    std::int32_t id = 0;
    std::string_view address;
    std::string_view owner;
};
constexpr auto OtherNoCases = std::to_array<OtherNoCase>({
    {0x71, "0x62c58f", "del borrado de la selección (0x622fb0, el F3 02), que el juego no abre"},
    {0x76, "0x62c880", "del gremio (el C1 51), que el juego no abre"},
});
// 0x6282dc..0x62839f: the yes/no dialogs 0x94, 0x96, 0x98, 0x99, 0x9a, 0xa3, 0xa8, 0xa9 and 0xaa run their two
// buttons (0xd5, 0x64; 0xd2 in 0xa3), like 0x62d756 with another y, and leave their state at 1 and 3 (2 and 4
// hovered). In 0x94, 0x98 and 0x99 (the low price, which 0x62845d sends to the same end) the first answers 1 and the
// second, or Esc, 2 (0x62a779..0x62a7e6).
constexpr std::int32_t WarningDialog = 0x94;
constexpr std::int32_t WarningButtonsX = 0xd5;
constexpr std::int32_t WarningButtonsY = 0x64;
constexpr std::int32_t ServerTimeButtonsY = 0xd2;
constexpr std::uint8_t WarningYes = 1;
constexpr std::uint8_t WarningNo = 2;
// The padding and the serial of the C1 05 41 in C3.
constexpr std::uint32_t C3Randoms = 2;
// 0x626460: the typed zen, signed, up to 100000000 (0x5f5e100); with more, dialog 0x75. Without the zen (the own plus
// what is already in the trade, unsigned), 0x74.
constexpr std::int32_t MaxTypedMoney = 100'000'000;
constexpr std::int32_t TooMuchMoneyDialog = 0x75;
constexpr std::int32_t NotEnoughMoneyDialog = 0x74;
// 0x62821f..0x62823a: what 0x73's close leaves: the field length, the two Tab fields and the zen mode.
constexpr std::int32_t ClosedDialogFieldLimit = 0x2a;

// 0x61c2b6..0x61c2c3: the key places it walks (0 to 0x71).
constexpr std::size_t OptionKeyPlaces = 0x72;
constexpr std::uint8_t NoKey = 0xff;
// 0x61c210's stack bytes: [10] the flags, [11..13] Q, W and E and [14] the chat log.
constexpr std::size_t FlagsByte = 10;
constexpr std::size_t FirstQuickSlotByte = 11;
constexpr std::size_t ChatWindowByte = 14;
constexpr std::uint8_t AutoAttackOn = 0x01;
constexpr std::uint8_t AutoAttackOff = 0x02;
constexpr std::uint8_t NoticeSoundOn = 0x04;
constexpr std::uint8_t NoticeSoundOff = 0x08;
constexpr std::uint8_t SlidesOff = 0x10;
// 0x61c3b2..0x61c3c5: the rows / 3 (IMUL by 0x55555556); 0x61c3d9: the transparency · 10.0f.
constexpr std::int32_t RowsPerStep = 3;
constexpr double AlphaSteps = 10.0;
constexpr unsigned NibbleShift = 4;

// The dispatch table, in the order of 0x623f78..0x6263d9. The generic OK rows are the ones the original compares
// before reaching it (0x73 and 0x8f), and its range handles them apart.
constexpr auto Routes = std::to_array<DialogRoute>({
    {Ui::EscapeMenuDialog, DialogStep::EscapeMenu, "0x623f90", ""},
    {ChaosMixModeDialog, DialogStep::ChaosMixMode, "0x625910", ""},
    {JewelMenuDialog, DialogStep::JewelMenu, "0x6259c6", ""},
    {JewelChoiceDialog, DialogStep::JewelChoice, "0x625b23", ""},
    {JewelUnmixDialog, DialogStep::JewelUnmix, "0x625cf4", ""},
    {JewelResultDialog, DialogStep::JewelResult, "0x625f98", ""},
    {0xa7, DialogStep::WarOutcome, "0x62601e", ""},
    {0x9c, DialogStep::ConfirmBox, "0x6260d1", ""},
    {0x91, DialogStep::ShopDialog, "0x6260f6", ""},
    {Ui::MessageBoxDialog, DialogStep::Buttons, "0x62d756", ""},
    {Ui::AnswersDialog, DialogStep::Buttons, "0x62d756", ""},
    {Ui::PagedDialog, DialogStep::Buttons, "0x62d756", ""},
    {0x8b, DialogStep::Buttons, "0x62d756", ""},
    {0x97, DialogStep::Buttons, "0x62d756", ""},
    {0x9b, DialogStep::Buttons, "0x62d756", ""},
    {0x71, DialogStep::Cut, "0x62a810", "CL9.4"},
    {LeaveNumberDialog, DialogStep::YesNo, "0x62a810", ""},
    {WarehouseNumberDialog, DialogStep::YesNo, "0x62a7f7", ""},
    {0x76, DialogStep::Cut, "0x62a7f7", "CL9.4"},
    {Ui::IgnoredOverChaosCastle, DialogStep::YesNo, "0x62a7f7", ""},
    {PartyRequestDialog, DialogStep::YesNo, "0x62a7f7", ""},
    {Ui::ForcedDialog, DialogStep::YesNo, "0x62a7f7", ""},
    {WarningDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::ItemNameDialog, DialogStep::Warning, "0x6282dc", ""},
    {ConfirmDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::MoneyTextDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::ChaosCastleDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::ServerTimeDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::ItemNameWithLuckDialog, DialogStep::Warning, "0x6282dc", ""},
    {BlessDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::NoticeQuestionDialog, DialogStep::Warning, "0x6282dc", ""},
    {Ui::DisconnectDialog, DialogStep::GenericOk, "0x6263df", ""},
    {0x6f, DialogStep::GenericOk, "0x6263df", ""},
    {0x1a, DialogStep::GenericOk, "0x6263df", ""},
    {0x1c, DialogStep::GenericOk, "0x6263df", ""},
    {EnterOnlyDialog, DialogStep::GenericOk, "0x6263df", ""},
    {ReopeningDialog, DialogStep::GenericOk, "0x6263df", ""},
});

bool InBox(const Ui::GameUiContext& context, const Ui::Rect& box)
{
    return context.mouseX >= box.x && context.mouseX < box.x + box.width && context.mouseY >= box.y &&
           context.mouseY < box.y + box.height;
}

// The box a click is tested on: where the open dialog's document put it, or the original's.
Ui::Rect ClickBoxOf(const Ui::GameUiContext& context, const ModuleStates& states, std::string_view zone, int index,
                    const Ui::Rect& original)
{
    return Ui::DialogZoneOr(states.dialogs, context.world.Dialogs(), zone, index, original);
}

// What the buttons leave: MouseUpdateTime (0x77f3b10) at 0, its max at 6 and the sound.
void PressTheButton(Kernel::WorldState& world, bool sound = true)
{
    world.Mouse().updateTime = 0;
    world.Mouse().updateTimeMax = DialogMouseUpdateTimeMax;
    if (sound)
        world.RequestSound(DialogSound);
}

// 0x62da70 and 0x628280: the waiting one becomes open.
void CloseTheDialog(Kernel::WorldState& world, bool sound = true)
{
    Ui::OpenTheWaitingDialog(world.Dialogs());
    PressTheButton(world, sound);
}

Core::Expected<Ui::IGameUiRequests*, std::string> RequestsOf(const Ui::GameUiContext& context, std::string_view where)
{
    if (context.requests == nullptr)
        return Core::Unexpected(std::format("{}: sin el cable ni Macro.txt", where));
    return context.requests;
}

// 0x61c210 and 0x61c170(Macro.txt): the options to the GS and the macros to disk.
Core::Expected<void, std::string> SaveTheOptions(const Ui::GameUiContext& context, const ModuleStates& states,
                                                 std::string_view where)
{
    auto requests = RequestsOf(context, where);
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    auto body = OptionBodyOf(context.world, states.chat, context.random, context.chosenSlot);
    if (!body.HasValue())
        return Core::Unexpected(std::move(body).Error());
    requests.Value()->SendOptionData(body.Value());
    return requests.Value()->SaveMacros(Tables::WrittenMacros(context.world.ChatInput().macros));
}

// 0x659290(0x100), without rand().
bool ChaosBoxOpen(const Ui::GameUiContext& context)
{
    Ui::PanelRegistry panels(context.world, context.random);
    return panels.IsOpen(Ui::ChaosBoxPanel);
}

// 0x555190(0x7d3a14c, Text[592], 2): the name is an empty .bss string.
Core::Expected<void, std::string> SayTheChaosBoxIsOpen(const Ui::GameUiContext& context, const ModuleStates& states,
                                                       std::string_view where)
{
    const std::optional<std::string_view> text = Ui::TextAt(context.texts, ChaosBoxOpenText);
    if (!text)
        return Core::Unexpected(std::format("{}: sin el texto {} de Text.bmd", where, ChaosBoxOpenText));
    if (context.measure == nullptr)
        return Core::Unexpected(std::format("{}: el mensaje del texto {} sin medidor", where, ChaosBoxOpenText));
    return Chat::AddGameMessage(context.world, states.chat, *context.measure, context.screen, {}, *text,
                                Ui::ErrorMessage);
}

// 0x62411c..: 0x576793c at 1 and the C3 F1 02 with `kind`: one rand() for the padding (0x62449a) and the serial
// (0x5767913) through the protection table (0x6244d0 and 0x6244f2), a byte encrypted again with another.
Core::Expected<void, std::string> RequestTheLogout(const Ui::GameUiContext& context, std::uint8_t kind,
                                                   std::string_view where)
{
    auto requests = RequestsOf(context, where);
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    context.world.GameUi().logoutRequested = true;
    static_cast<void>(context.random.Next());
    std::uint8_t serialDepth = 0;
    {
        const Models::LogicalAccess serial(serialDepth, context.random, Models::SerialCloseRandoms);
    }
    requests.Value()->RequestLogout(kind);
    return {};
}

Core::Expected<void, std::string> PressTheEscapeMenuButton(const Ui::GameUiContext& context, const ModuleStates& states,
                                                           std::int32_t button)
{
    switch (button)
    {
    case ExitGameButton:
    {
        // 0x624036: the log (0x41fa40 and 0x41fc10(1)); in scene 5, the F3 30, Macro.txt (0x6d6220) and the chaos box.
        if (auto requests = RequestsOf(context, "0x624036"); requests.HasValue())
            requests.Value()->Log("> Menu - Exit game.");
        if (auto saved = SaveTheOptions(context, states, "0x62405d"); !saved.HasValue())
            return saved;
        if (ChaosBoxOpen(context))
            return SayTheChaosBoxIsOpen(context, states, "0x624093");
        return RequestTheLogout(context, Protocol::Session::LogoutQuitsTheGame, "0x62411c");
    }
    case AnotherServerButton:
    {
        // 0x6247ee: the log; the chaos box or the F1 02 with 2, and then, in scene 5, the F3 30 and Macro.txt
        // (0x6d6250, 0x624ec0).
        if (auto requests = RequestsOf(context, "0x6247ee"); requests.HasValue())
            requests.Value()->Log("> Menu - Join another server.");
        if (ChaosBoxOpen(context))
        {
            if (auto said = SayTheChaosBoxIsOpen(context, states, "0x624844"); !said.HasValue())
                return said;
        }
        else if (auto logout = RequestTheLogout(context, Protocol::Session::LogoutReturnsToServerList, "0x624851");
                 !logout.HasValue())
            return logout;
        return SaveTheOptions(context, states, "0x624ed5");
    }
    case AnotherCharacterButton:
    {
        // 0x624eec: the log; in scene 5, the F3 30 and Macro.txt (0x6d6288); the chaos box or the F1 02 with 1.
        if (auto requests = RequestsOf(context, "0x624eec"); requests.HasValue())
            requests.Value()->Log("> Menu - Join with another character.");
        if (auto saved = SaveTheOptions(context, states, "0x624f13"); !saved.HasValue())
            return saved;
        if (ChaosBoxOpen(context))
            return SayTheChaosBoxIsOpen(context, states, "0x624f45");
        return RequestTheLogout(context, Protocol::Session::LogoutReturnsToSelection, "0x624f4a");
    }
    case OptionsButton:
        // 0x625538 opened dialog 0x93 here; MuRet asks the scene for the options panel, and the menu closes as with the
        // other buttons.
        context.world.GameUi().optionsRequested = true;
        return {};
    default:
        return {};
    }
}

// 0x623f90..0x62410b: the Esc menu (dialog 0x6e) in scene 5, with five buttons.
Core::Expected<void, std::string> StepTheEscapeMenu(const Ui::GameUiContext& context, const ModuleStates& states)
{
    Ui::DialogState& dialogs = context.world.Dialogs();
    if (context.world.Cursor().count > 0)
        return {};
    for (std::int32_t button = 0; button < EscapeMenuButtons; ++button)
    {
        // 0x623fdf..0x623fe6: (6 + 3i) · 10.
        const std::int32_t top = (6 + 3 * button) * 10;
        const Ui::Rect box = ClickBoxOf(context, states, "fila-clic", button,
                                        {.x = EscapeMenuLeft,
                                         .y = top,
                                         .width = EscapeMenuRight - EscapeMenuLeft,
                                         .height = EscapeMenuButtonHeight});
        if (!InBox(context, box) || !context.world.Mouse().pendingClick)
            continue;
        context.world.Mouse().pendingClick = false;
        // 0x62402f: the table 0x62dac4 for the first four; the three that request something come back to 0x62409b.
        if (auto pressed = PressTheEscapeMenuButton(context, states, button); !pressed.HasValue())
            return pressed;
        // 0x6240a1: the waiting one becomes open.
        Ui::OpenTheWaitingDialog(dialogs);
        PressTheButton(context.world);
    }
    return {};
}

// The answer whose zone `respuesta` holds the mouse, its x edges in and its bottom out (0x62d948..0x62d9a9: a mouse
// above the first, or below the last, has none).
std::optional<std::int32_t> AnswerUnderTheMouse(const Ui::GameUiContext& context, const ModuleStates& states)
{
    const Ui::DialogBoxState& box = context.world.DialogBox();
    const std::int32_t answersTop =
        Ui::DialogTextTop(box, Ui::AnswersDialog) + box.lineCount * Ui::DialogLineStep; // 0x62d943..0x62d94a
    for (std::int32_t answer = 0; answer < box.answerCount; ++answer)
    {
        const Ui::Rect zone = ClickBoxOf(context, states, "respuesta", answer, Ui::AnswerBoxOf(answersTop, answer));
        if (zone.x <= context.mouseX && context.mouseX <= zone.x + zone.width && zone.y <= context.mouseY &&
            context.mouseY < zone.y + zone.height)
            return answer;
    }
    return std::nullopt;
}

// 0x62d91d..0x62da57: 0x8d's answers. With the mouse over one and the click, the click goes off, the buttons leave
// their part and the waiting dialog becomes open; with the answer's +0x130 in Dialog.bmd at 0 or more, 0x632f70 shows
// it.
Core::Expected<void, std::string> StepTheAnswers(const Ui::GameUiContext& context, const ModuleStates& states)
{
    const std::optional<std::int32_t> under = AnswerUnderTheMouse(context, states);
    bool& click = context.world.Mouse().pendingClick;
    if (!under || !click)
        return {};
    const std::int32_t answer = *under;
    const Ui::DialogBoxState& box = context.world.DialogBox();
    // 0x62d9af..0x62d9ca: the count of 0x6d5e28's record in Dialog.bmd (+0x12c), with 1 as the minimum.
    const Tables::DialogTable& table = states.tables.dialogs;
    if (box.dialogIndex < 0 || static_cast<std::size_t>(box.dialogIndex) >= table.size())
        return Core::Unexpected(std::format("0x62d9b8: el diálogo {} no está en Dialog.bmd", box.dialogIndex));
    const Tables::DialogRecord& dialog = table[static_cast<std::size_t>(box.dialogIndex)];
    if (answer >= std::max(dialog.answerCount, 1))
        return {};
    if (static_cast<std::size_t>(answer) >= dialog.next.size())
        return Core::Unexpected(std::format("0x62d9fe: la respuesta {} pasa las 10 de Dialog.bmd", answer));
    click = false;
    PressTheButton(context.world);
    const std::int32_t next = dialog.next[static_cast<std::size_t>(answer)];
    Ui::OpenTheWaitingDialog(context.world.Dialogs());
    if (next < 0)
        return {};
    return Ui::OpenTheAnswersDialog(context.world.DialogBox(), context.world.Dialogs(), &table, context.texts, next);
}

// 0x62d756..0x62da57: the boxes with buttons; Enter or a button closes them, except 0x8d, which goes on to its answers.
Core::Expected<void, std::string> StepTheButtons(const Ui::GameUiContext& context, const ModuleStates& states)
{
    Ui::DialogBoxState& box = context.world.DialogBox();
    const Ui::Point mouse{context.mouseX, context.mouseY};
    const std::array<Ui::Rect, 2> boxes{ClickBoxOf(context, states, "boton", 0, Ui::BoxButtonBoxOf(box.buttons[0])),
                                        ClickBoxOf(context, states, "boton", 1, Ui::BoxButtonBoxOf(box.buttons[1]))};
    const std::int32_t selected =
        Ui::StepTheDialogButtons(box, boxes, mouse, context.world.Mouse().pendingClick, context.world.Mouse().leftHeld);
    // 0x62d7eb: the arrows read the click after the buttons.
    if (context.world.Dialogs().current == Ui::PagedDialog)
    {
        const Ui::DialogArrowBoxes original;
        const Ui::DialogArrowBoxes arrows{.previous = ClickBoxOf(context, states, "flecha-clic", 0, original.previous),
                                          .next = ClickBoxOf(context, states, "flecha-clic", 1, original.next)};
        if (auto paged = Ui::StepTheDialogPages(box, context.texts, mouse, context.world.Mouse().pendingClick, arrows);
            !paged.HasValue())
            return paged;
    }
    // 0x62d911: 0x8d does not reach 0x62da58's close (neither Enter nor its buttons close it).
    if (context.world.Dialogs().current == Ui::AnswersDialog)
        return StepTheAnswers(context, states);
    // 0x62da58..0x62da94.
    if (context.world.GameUi().enterPressed)
        context.world.GameUi().enterPressed = false;
    else if (selected == -1)
        return {};
    CloseTheDialog(context.world);
    return {};
}

// 0x625910..0x6259c5: the chaos box mode (0x8e). With the click, the button under the mouse leaves its number in
// 0x7d3a114 (the mode 0x5fd4b0 and the box's drawing read) and closes, without sound or MouseUpdateTime. The drawing
// puts the buttons 10 pixels lower. MuRet spends the click, which the original leaves for the walk (Q-C945).
Core::Expected<void, std::string> StepTheChaosMixMode(const Ui::GameUiContext& context, const ModuleStates& states)
{
    if (!context.world.Mouse().pendingClick)
        return {};
    for (std::int32_t mode = 0; mode < MixModes; ++mode)
    {
        const Ui::DialogPlace place = Ui::ChaosModePress(mode);
        const Ui::Rect box = ClickBoxOf(context, states, place.zone, place.index, place.box);
        if (!box.ContainsClosed({context.mouseX, context.mouseY}))
            continue;
        states.chaosMix.chaosMixMode = mode;
        context.world.Mouse().pendingClick = false;
        context.world.Mouse().leftHeld = false;
        Ui::OpenTheWaitingDialog(context.world.Dialogs());
        return {};
    }
    return {};
}

// 0x62649e..0x626f06, with the trade open (0x659290(0x20), one rand()): the typed zen against the own (+0xecc of the
// own record, opened at 0x6264b3..0x626784 and closed at 0x626f06..0x62820a) plus what is already in the trade
// (0x78abab8), unsigned. Without it, 0x74 instead of 0x73. With it: the own OK, if it was on, goes off and the C1 04 3C
// goes with 0 in C3 (0x626598..0x626b07, the padding and the serial); with zen in the trade (signed), 0x78abac8 at
// 0x96; the zen goes to 0x57678ac and in the C1 08 3A with the XOR32, without C3 (0x626b2a..0x626eaf); and 0x73 closes.
Core::Expected<void, std::string> OfferTheTypedMoney(const Ui::GameUiContext& context)
{
    Kernel::TradeState& trade = context.world.Trade();
    const auto typed = static_cast<std::uint32_t>(context.world.ChatInput().typedMoney);
    const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
    if (typed > context.world.OwnCharacter().zen + trade.ownMoney)
    {
        Ui::PushDialog(context.world.Dialogs(), 0);
        Ui::PushDialog(context.world.Dialogs(), NotEnoughMoneyDialog);
        return {};
    }
    auto requests = RequestsOf(context, "0x626b07");
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    if (trade.ownOk != 0)
    {
        trade.ownOk = 0;
        context.random.Discard(C3Randoms);
        requests.Value()->SendGamePacket(Protocol::Social::WriteTradeOkButton(0));
    }
    if (static_cast<std::int32_t>(trade.ownMoney) > 0)
        trade.okWait = Kernel::TradeOkWait;
    trade.sentMoney = typed;
    requests.Value()->SendGamePacket(Protocol::Social::WriteTradeMoney(typed));
    Ui::PushDialog(context.world.Dialogs(), 0);
    return {};
}

// 0x626460..0x6270ed and 0x628215..0x6282c8: 0x73's OK (the trade zen), only with Enter. With more than 100000000,
// 0x75 in its place (0x6236f0(0) and 0x6236f0(0x75) inline); otherwise, with the trade open, the zen; without the
// trade, the warehouse's (0x6270ed, the 81 by 0x78abacc, Npc::MoveTheWarehouseMoney). At the end, the text fields
// empty (0x553570(0)), length 0x2a, two Tab fields, the zen mode and the chat field at 0, and the button.
Core::Expected<void, std::string> StepTheMoneyOk(const Ui::GameUiContext& context, const ModuleStates& states)
{
    if (context.world.ChatInput().typedMoney > MaxTypedMoney)
    {
        Ui::PushDialog(context.world.Dialogs(), 0);
        Ui::PushDialog(context.world.Dialogs(), TooMuchMoneyDialog);
    }
    else
    {
        Ui::PanelRegistry panels(context.world, context.random);
        if (panels.IsOpen(Ui::TradePanel))
        {
            if (auto offered = OfferTheTypedMoney(context); !offered.HasValue())
                return offered;
        }
        else if (auto moved = Npc::MoveTheWarehouseMoney(context, states.items); !moved.HasValue())
            return moved;
    }
    Ui::ResetTheTextBuffers(context.world.ChatInput(), false);
    context.world.ChatInput().dialogFieldLimit = ClosedDialogFieldLimit;
    context.world.ChatInput().fieldCount = Ui::ChatFieldCount;
    context.world.ChatInput().moneyField = 0;
    context.world.GameUi().chatOpen = false;
    PressTheButton(context.world);
    return {};
}

// 0x6263df..0x62645a and 0x62825c..0x6282c8
Core::Expected<void, std::string> StepTheGenericOk(const Ui::GameUiContext& context, const ModuleStates& states)
{
    const std::int32_t id = context.world.Dialogs().current;
    const bool enter = context.world.GameUi().enterPressed;
    context.world.GameUi().enterPressed = false;
    bool& click = context.world.Mouse().pendingClick;
    const Ui::Rect ok = ClickBoxOf(context, states, "aceptar-clic", -1,
                                   {.x = OkLeft, .y = OkTop, .width = OkRight - OkLeft, .height = OkBottom - OkTop});
    if (id != EnterOnlyDialog && InBox(context, ok) && click)
        click = false;
    else if (!enter)
        return {};
    if (std::ranges::find(QuittingDialogs, id) != QuittingDialogs.end())
    {
        // 0x628299: WM_DESTROY frees the audio (0x4b32fd..0x4b3307) before 0x6282c3's sound.
        context.world.GameUi().destroyRequested = true;
        CloseTheDialog(context.world, false);
        return {};
    }
    // 0x626460..0x6282c8: the trade or warehouse zen, with its tail.
    if (id == EnterOnlyDialog)
        return StepTheMoneyOk(context, states);
    if (id == ReopeningDialog)
    {
        // 0x628264..0x62827b: it closes and opens the warehouse keypad at 6.
        Ui::OpenTheWaitingDialog(context.world.Dialogs());
        Npc::OpenTheKeypad(context.world, context.random, ReopenedKeypadMode);
        PressTheButton(context.world);
        return {};
    }
    CloseTheDialog(context.world);
    return {};
}

// The warning's button `index` (0xa8's third, 2) on its zone `boton`: [x + 0xd5, x + w + 0xd5] × [y + top, y + h +
// top], signed and edges included.
bool OverTheWarningButton(const Ui::GameUiContext& context, const ModuleStates& states, int index,
                          const Ui::DialogButton& button, std::int32_t top)
{
    const Ui::Rect box = ClickBoxOf(
        context, states, "boton", index,
        {.x = button.x + WarningButtonsX, .y = button.y + top, .width = button.width, .height = button.height});
    return box.ContainsClosed({context.mouseX, context.mouseY});
}

// 0x6282dc..0x62843f: the two yes/no buttons. Each starts at its state (1 and 3) and, hovered, adds 1 and, with the
// click, stays chosen. The first button that holds the press takes it, so a skin that puts two over each other answers
// once. In 0xa8, the third (0x7d36908, stateless) with the mouse and the click sets the first to 2
// (0x6283a1..0x628409). Then the click and the button down at 0 and, with Esc, the second at 1 (at 2 in 0xa8,
// 0x62841e). It returns each one's choice: 0 the yes, 1 the no, 2 0xa8's third and −1 nothing.
std::array<std::int32_t, 2> StepTheWarningButtons(const Ui::GameUiContext& context, const ModuleStates& states,
                                                  bool escape)
{
    Ui::DialogBoxState& box = context.world.DialogBox();
    const std::int32_t id = context.world.Dialogs().current;
    const std::int32_t top = id == Ui::ServerTimeDialog ? ServerTimeButtonsY : WarningButtonsY;
    std::array<std::int32_t, 2> chosen{-1, -1};
    bool press = context.world.Mouse().pendingClick;
    for (std::size_t index = 0; index < chosen.size(); ++index)
    {
        Ui::DialogButton& button = box.buttons[index];
        button.state = static_cast<std::int32_t>(1 + 2 * index);
        if (!OverTheWarningButton(context, states, static_cast<int>(index), button, top))
            continue;
        if (press)
            chosen[index] = static_cast<std::int32_t>(index);
        press = false;
        ++button.state;
    }
    if (press && id == Ui::ItemNameWithLuckDialog &&
        OverTheWarningButton(context, states, Ui::LuckThirdZone, box.thirdButton, top))
        chosen[0] = ThirdChoice;
    context.world.Mouse().pendingClick = false;
    context.world.Mouse().leftHeld = false;
    if (escape)
        chosen[1] = id == Ui::ItemNameWithLuckDialog ? ThirdChoice : 1;
    return chosen;
}

// 0x628c11, 0x6293ea and 0x629c85: the dialogs' 26 uses the inventory's same checks, wait and C3.
Core::Expected<void, std::string> UseTheDialogItem(const Ui::GameUiContext& context, const ModuleStates& states,
                                                   const Items::InventoryUse& use)
{
    Items::InventoryServices services = context.inventory != nullptr ? *context.inventory : Items::InventoryServices{};
    services.sendUseItem = [&context, where = use.where](const Protocol::Items::UseItem& item)
    {
        if (!context.sendNpcWindow)
            return Core::Expected<void, std::string>(Core::Unexpected(std::format("{}: el 26 sin la sesión", where)));
        return context.sendNpcWindow(Protocol::Items::WriteUseItem(item));
    };
    Ui::PanelRegistry panels(context);
    const auto used = Items::UseInventoryItemOn(
        Items::InventoryMoveContext{
            .world = context.world, .items = states.items, .random = context.random, .services = services},
        panels, use);
    if (!used.HasValue())
        return used;
    CloseTheDialog(context.world);
    return {};
}

// 0x628521..0x628ac7: 0x9a. The no closes; the yes, with the dialogs' item, sends the AF 01 and closes.
Core::Expected<void, std::string> AnswerTheChaosCastle(const Ui::GameUiContext& context, const ModuleStates& states,
                                                       std::int32_t entry)
{
    if (entry == 1)
    {
        CloseTheDialog(context.world);
        return {};
    }
    const std::uint32_t item = states.items.dialogItem.scalar1Low;
    if (item == NoDialogItem)
        return {};
    const auto level = static_cast<std::uint8_t>((item >> ItemLevelShift) & ItemLevelMask);
    const auto slot = static_cast<std::uint8_t>(context.world.Cursor().slot78a6758 & 0xff);
    if (auto sent = Ui::SendToTheNpcWindow(context, Protocol::Npc::WriteChaosCastleEntry(level, slot),
                                           "0x6289b9: el C1 06 AF 01");
        !sent.HasValue())
        return sent;
    CloseTheDialog(context.world);
    return {};
}

// 0x628b8f..0x629bfd: 0xa8. The 2 (the third or Esc) closes without the sound; 0 and 1 stay in 0x78abb26 and use the
// item.
Core::Expected<void, std::string> AnswerTheLuck(const Ui::GameUiContext& context, const ModuleStates& states,
                                                std::int32_t entry)
{
    if (entry == ThirdChoice)
    {
        Ui::OpenTheWaitingDialog(context.world.Dialogs());
        context.world.Mouse().updateTime = 0;
        context.world.Mouse().updateTimeMax = DialogMouseUpdateTimeMax;
        return {};
    }
    context.world.GameUi().field78abb26 = static_cast<std::uint8_t>(entry);
    return UseTheDialogItem(context, states,
                            {.slot = states.items.dialogItemCell + Items::FirstInventoryGridSlot,
                             .where = entry == 0 ? "0x6293ea" : "0x628c11"});
}

// 0x62a42b..0x62a771: 0xaa. The no closes; the yes sends the D0 00 and closes.
Core::Expected<void, std::string> AnswerTheNotice(const Ui::GameUiContext& context, std::int32_t entry)
{
    if (entry == 0)
    {
        if (auto sent = Ui::SendToTheNpcWindow(context, Protocol::Npc::WriteNoticeYes(), "0x62a65a: el C1 04 D0 00");
            !sent.HasValue())
            return sent;
    }
    CloseTheDialog(context.world);
    return {};
}

// 0x628ae4..0x628b63: 0x96. The yes closes and opens 0xa8 with the dialogs' item.
Core::Expected<void, std::string> AnswerTheItemName(const Ui::GameUiContext& context, const ModuleStates& states,
                                                    bool yes)
{
    if (!yes)
    {
        CloseTheDialog(context.world);
        return {};
    }
    Ui::OpenTheWaitingDialog(context.world.Dialogs());
    if (auto opened =
            Ui::OpenTextDialog(context.world.DialogBox(), context.world.Dialogs(), context.texts, LuckDialogLines,
                               LuckDialogText, Ui::ItemNameWithLuckDialog, &states.items.dialogItem);
        !opened.HasValue())
        return opened;
    PressTheButton(context.world);
    return {};
}

// The jewel on an item: the yes uses it (0x629c57..0x629c85); the no (0x629c41..0x629c4d) drops the jewel and puts it
// back in its place.
Core::Expected<void, std::string> AnswerTheJewel(const Ui::GameUiContext& context, const ModuleStates& states, bool yes)
{
    if (yes)
        return UseTheDialogItem(context, states,
                                {.slot = context.world.DialogBox().jewelCell + Items::FirstInventoryGridSlot,
                                 .target = context.world.DialogBox().jewelTarget,
                                 .where = "0x629c85"});
    context.world.DialogBox().jewelCell = 0;
    context.world.DialogBox().jewelTarget = 0;
    const Items::InventoryServices none{};
    const Items::InventoryServices& services = context.inventory != nullptr ? *context.inventory : none;
    if (auto returned = Items::ReturnTheCursorItem(Items::InventoryMoveContext{
            .world = context.world, .items = states.items, .random = context.random, .services = services});
        !returned.HasValue())
        return returned;
    CloseTheDialog(context.world);
    return {};
}

// 0x6282dc..0x62a7f6: the yes/no dialogs of 0x6282dc, each choice in the buttons' order. 0x94, 0x98 and 0x99 set
// 0x6c932e to 1 with the first and to 2 with the second, each with the close (the waiting one becomes open) and the
// sound; with both, both in that order.
Core::Expected<void, std::string> StepTheWarning(const Ui::GameUiContext& context, const ModuleStates& states,
                                                 bool escape)
{
    const std::int32_t id = context.world.Dialogs().current;
    const std::array<std::int32_t, 2> chosen = StepTheWarningButtons(context, states, escape);
    for (const std::int32_t entry : chosen)
    {
        if (id == Ui::ItemNameWithLuckDialog)
        {
            if (entry < 0 || entry > ThirdChoice)
                continue;
            if (auto answered = AnswerTheLuck(context, states, entry); !answered.HasValue())
                return answered;
            continue;
        }
        if (entry != 0 && entry != 1)
            continue;
        const bool yes = entry == 0;
        if (id == Ui::ChaosCastleDialog)
        {
            if (auto answered = AnswerTheChaosCastle(context, states, entry); !answered.HasValue())
                return answered;
        }
        else if (id == Ui::NoticeQuestionDialog)
        {
            if (auto answered = AnswerTheNotice(context, entry); !answered.HasValue())
                return answered;
        }
        else if (id == WarningDialog || id == ConfirmDialog || id == Ui::MoneyTextDialog)
        {
            // 0x62a779..0x62a7e6.
            context.world.Trade().warningByte = yes ? WarningYes : WarningNo;
            CloseTheDialog(context.world);
        }
        else if (id == Ui::ItemNameDialog)
        {
            if (auto answered = AnswerTheItemName(context, states, yes); !answered.HasValue())
                return answered;
        }
        else if (id == Ui::ServerTimeDialog)
        {
            // 0x62846f..0x628500: the jewel mix question.
            if (auto answered = ChaosMix::AnswerTheJewelMix(context, states.chaosMix, yes); !answered.HasValue())
                return answered;
        }
        else if (auto answered = AnswerTheJewel(context, states, yes); !answered.HasValue())
            return answered;
    }
    return {};
}

// The yes (1) or no (0) answer to the invitation (0x77, the C1 05 41 with 0x78aba4c's key in C3) or to the trade
// request (0x78, the C1 04 37 with the XOR32, in clear).
Core::Expected<void, std::string> Answer(const Ui::GameUiContext& context, std::int32_t id, std::uint8_t accepted,
                                         std::string_view where)
{
    auto requests = RequestsOf(context, where);
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    if (id == PartyRequestDialog)
    {
        context.random.Discard(C3Randoms);
        const auto key = static_cast<std::uint16_t>(context.world.Party().requestKey & 0xffff);
        requests.Value()->SendGamePacket(Protocol::Party::WritePartyRequestResult(accepted, key));
        return {};
    }
    requests.Value()->SendGamePacket(Protocol::Social::WriteTradeResponse(accepted));
    return {};
}

// 0x62b372 and 0x62c567: the ten bytes of 0x7798bf8 (two DWORDs and a WORD) and their length (0x7758590) at 0.
void ClearTheTypedNumber(Ui::ChatInputState& input)
{
    std::fill_n(input.messageBuffer.begin(), Protocol::Guild::LeaveNumberSize, '\0');
    input.messageLength = 0;
}

// 0x62a878..0x62b38d, 0x7d's yes: with 0x6c7b8c at 1, GetText of the number EDIT ([0x5763508]) into 0x7798bf8 (0xff)
// and SetText(0); the C1 17 53 with the ten bytes of slot 0x6d5e2c of 0x787a5e8 (of 0xe) and the ten of 0x7798bf8,
// with the XOR32 and in clear through the socket (no rand()), and those ten bytes and their length at 0.
Core::Expected<void, std::string> SendTheLeave(const Ui::GameUiContext& context, const ModuleStates& states)
{
    auto requests = RequestsOf(context, "0x62a878");
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    Ui::ChatInputState& input = context.world.ChatInput();
    Ui::ReadTheNumberField(input, input.messageBuffer);
    Ui::ClearTheNumberField(input);
    // 0x62a91c: 0x6d5e2c is −1 in the .data and 0x64faa0 sets it (−1 without the name). The slot −1 is the ten bytes
    // from 0x787a5da, which nothing writes: the name goes in zeros. Any other slot outside the 80 reads other memory
    // (Q-C1296).
    const std::int32_t member = states.guild.kickMember;
    if (member < -1 || member >= static_cast<std::int32_t>(Kernel::GuildMemberSlots))
        return Core::Unexpected(std::format("0x62a91c: el lugar {} de 0x6d5e2c lee fuera de los {} miembros de "
                                            "0x787a5e8 (Q-C1296)",
                                            member, Kernel::GuildMemberSlots));
    Protocol::FrontEnd::NameBytes name{};
    if (member >= 0)
    {
        const Kernel::GuildMemberSlot& slot = states.guild.members[static_cast<std::size_t>(member)];
        for (std::size_t index = 0; index < name.size(); ++index)
            name[index] = static_cast<std::byte>(slot.name[index]);
    }
    Protocol::Guild::LeaveNumber number{};
    for (std::size_t index = 0; index < number.size(); ++index)
        number[index] = static_cast<std::byte>(input.messageBuffer[index]);
    requests.Value()->SendGuildPacket(Protocol::Guild::WriteLeave(name, number));
    ClearTheTypedNumber(input);
    return {};
}

// The number EDIT when its dialog closes: empty, hidden and without the keyboard. The original left it shown and
// focused, and the no did not empty it (Q-C1295, fixed).
void PutTheNumberFieldAway(Ui::ChatInputState& input)
{
    Ui::ClearTheNumberField(input);
    Ui::ShowTheNumberField(input, Ui::HiddenWindow);
}

// 0x62b39c (0x7f's yes) and 0x62c5c2 (the no): the answer to the 61's war request, the C1 04 61 [1 or 0] with the
// XOR32 and in clear through the socket, without rand().
Core::Expected<void, std::string> AnswerTheWar(const Ui::GameUiContext& context, bool accept)
{
    auto requests = RequestsOf(context, accept ? "0x62b39c" : "0x62c5c2");
    if (!requests.HasValue())
        return Core::Unexpected(std::move(requests).Error());
    requests.Value()->SendGuildPacket(Protocol::Guild::WriteWarAnswer(accept));
    return {};
}

// 0x62aca2..0x62b38d: type 1, atoi of 0x78ab9fc and the ten bytes of the chat buffer, with XOR32 and C3.
Core::Expected<void, std::string> SendTheWarehouseConfirmation(const Ui::GameUiContext& context)
{
    auto requests = RequestsOf(context, "0x62aca2");
    if (!requests.HasValue())
        return Core::Unexpected(requests.Error());
    const auto& typed = context.world.WarehouseLock().typedNumber;
    const auto password = static_cast<std::uint16_t>(static_cast<std::uint32_t>(Crt::Atoi(std::string_view(
                                                         reinterpret_cast<const char*>(typed.data()), typed.size()))) &
                                                     0xffff);
    Protocol::Npc::WarehouseNumber number{};
    for (std::size_t index = 0; index < number.size(); ++index)
        number[index] = static_cast<std::byte>(context.world.ChatInput().messageBuffer[index]);
    context.random.Discard(C3Randoms);
    requests.Value()->SendGamePacket(Protocol::Npc::WriteWarehousePassword(1, password, number));
    ClearTheTypedNumber(context.world.ChatInput());
    return {};
}

// The yes (0x62a86b, the table 0x62daf4): the party invitation (0x62bb1d), the trade request (0x62c20a), 0x7d's
// number (0x62a878) and 0x7f's war request (0x62b39c).
Core::Expected<void, std::string> AnswerYes(const Ui::GameUiContext& context, const ModuleStates& states,
                                            std::int32_t id)
{
    if (id == LeaveNumberDialog)
        return SendTheLeave(context, states);
    if (id == WarehouseNumberDialog)
        return SendTheWarehouseConfirmation(context);
    if (id == Ui::IgnoredOverChaosCastle)
        return AnswerTheWar(context, true);
    return Answer(context, id, 1, id == PartyRequestDialog ? "0x62bb1d" : "0x62c20a");
}

// 0x62a7f7..0x62d745: the yes, which spends the click and closes (0x62c4ac), and then the no with the dialog left,
// which also enters with Esc. With another case of the no table, its range stops; with no case, only the close.
Core::Expected<void, std::string> StepTheYesNo(const Ui::GameUiContext& context, const ModuleStates& states,
                                               bool escape)
{
    bool& click = context.world.Mouse().pendingClick;
    std::int32_t id = context.world.Dialogs().current;
    const auto inButton = [&context, &states](std::string_view zone, std::int32_t left, std::int32_t width)
    {
        return InBox(context, ClickBoxOf(context, states, zone, -1,
                                         {.x = left, .y = YesNoTop, .width = width, .height = YesNoBottom - YesNoTop}));
    };
    const auto asksForANumber = [&id] { return id == LeaveNumberDialog || id == WarehouseNumberDialog; };
    const bool narrowYes = asksForANumber();
    if (inButton("si-clic", narrowYes ? NarrowYesLeft : YesLeft, narrowYes ? NarrowWidth : YesNoWidth) && click)
    {
        click = false;
        if (auto said = AnswerYes(context, states, id); !said.HasValue())
            return said;
        if (asksForANumber())
            PutTheNumberFieldAway(context.world.ChatInput());
        CloseTheDialog(context.world);
        id = context.world.Dialogs().current;
    }
    const bool narrowNo = id == 0x71 || asksForANumber();
    if (inButton("no-clic", narrowNo ? NarrowNoLeft : NoLeft, narrowNo ? NarrowWidth : YesNoWidth) && click)
        click = false;
    else if (!escape)
        return {};
    if (const auto other = std::ranges::find(OtherNoCases, id, &OtherNoCase::id); other != OtherNoCases.end())
        return Core::Unexpected(
            std::format("0x62c560: el no del diálogo {:#x} ({}) es {} (08 P-C363)", id, other->address, other->owner));
    // 0x62c567: 0x7d's no clears 0x7798bf8's number.
    if (asksForANumber())
    {
        ClearTheTypedNumber(context.world.ChatInput());
        PutTheNumberFieldAway(context.world.ChatInput());
    }
    // 0x62c5c2: 0x7f's no sends the C1 04 61 00 and leaves the guild without war or rival (0x4c1800, which it calls
    // twice at 0x62c854 and 0x62c86a; the second changes nothing).
    if (id == Ui::IgnoredOverChaosCastle)
    {
        if (auto said = AnswerTheWar(context, false); !said.HasValue())
            return said;
        Guild::ClearTheWar(context.world, states.guild);
    }
    if (id == PartyRequestDialog || id == Ui::ForcedDialog)
    {
        if (auto said = Answer(context, id, 0, id == PartyRequestDialog ? "0x62cd52" : "0x62d4a2"); !said.HasValue())
            return said;
    }
    CloseTheDialog(context.world);
    return {};
}

// 0x62601e..0x6260d0: inclusive edges, without sound or MouseUpdateTime. Its box, 18 units above the button's art, is
// the document's "aceptar-clic". The original did not consume the click, and the hero walked with it (Q-C454, fixed).
void StepTheWarOutcome(const Ui::GameUiContext& context, const Events::EventsState& events)
{
    constexpr Ui::Rect Original{285, 262, 70, 20};
    const Ui::Rect box =
        Ui::ZoneOfTheOpeningOr(&events.noticeZones, context.world.Dialogs().openings, "aceptar-clic", -1, Original);
    if (!context.world.Mouse().pendingClick || context.mouseX < box.x || context.mouseX > box.x + box.width ||
        context.mouseY < box.y || context.mouseY > box.y + box.height)
        return;
    context.world.Mouse().pendingClick = false;
    context.world.Mouse().leftHeld = false;
    context.world.GuildBattle().guildWarOutcome = {};
    context.world.GuildBattle().timeValue = 0;
    Ui::PushDialog(context.world.Dialogs(), 0);
}
} // namespace

void PressTheDialogButton(Kernel::WorldState& world)
{
    PressTheButton(world);
}

std::span<const DialogRoute> DialogRoutes()
{
    return Routes;
}

DialogRoute DialogRouteOf(std::int32_t id)
{
    const auto found = std::ranges::find(Routes, id, &DialogRoute::id);
    if (found != Routes.end())
        return *found;
    return DialogRoute{.id = id, .step = DialogStep::GenericOk, .address = "0x6263df", .wave = ""};
}

Core::Expected<void, std::string> StepTheOpenDialog(const Ui::GameUiContext& context, const ModuleStates& states,
                                                    bool escape)
{
    const std::int32_t id = context.world.Dialogs().current;
    if (id == 0)
        return {};
    const DialogRoute route = DialogRouteOf(id);
    switch (route.step)
    {
    case DialogStep::EscapeMenu:
        return StepTheEscapeMenu(context, states);
    case DialogStep::Buttons:
        return StepTheButtons(context, states);
    case DialogStep::GenericOk:
        return StepTheGenericOk(context, states);
    case DialogStep::YesNo:
        return StepTheYesNo(context, states, escape);
    case DialogStep::ChaosMixMode:
        return StepTheChaosMixMode(context, states);
    case DialogStep::JewelMenu:
        return ChaosMix::StepTheJewelMenu(context, states.chaosMix, states.dialogs);
    case DialogStep::JewelChoice:
        return ChaosMix::StepTheJewelChoice(context, states.chaosMix, states.chat, states.dialogs);
    case DialogStep::JewelUnmix:
        return ChaosMix::StepTheJewelUnmix(context, states.chaosMix, states.chat, states.dialogs);
    case DialogStep::JewelResult:
        return ChaosMix::StepTheJewelResult(context, states.chaosMix, states.dialogs);
    case DialogStep::ConfirmBox:
        return PersonalShop::StepTheConfirmBox(context, states.social.confirmBox, states.dialogs);
    case DialogStep::ShopDialog:
        return PersonalShop::StepTheShopDialog(context, states.chat, states.dialogs);
    case DialogStep::Warning:
        return StepTheWarning(context, states, escape);
    case DialogStep::WarOutcome:
        StepTheWarOutcome(context, states.events);
        return {};
    case DialogStep::Cut:
        break;
    }
    return Core::Unexpected(std::format("{}: el diálogo {:#x} es de la {}", route.address, id, route.wave));
}

Core::Expected<Protocol::Player::OptionBody, std::string> OptionBodyOf(Kernel::WorldState& world,
                                                                       const Chat::ChatRuntime& chat,
                                                                       Crt::CrtRandom& random,
                                                                       std::optional<std::uint8_t> chosenSlot)
{
    if (!chosenSlot || *chosenSlot >= Kernel::OwnSkillKeyPlaces)
        return Core::Unexpected(std::string("0x61c2c6: sin elegido (0x6d5edc), el F3 30 lee fuera de las teclas de "
                                            "las skills (+0x16c del registro propio)"));
    Protocol::Player::OptionBody body{};
    {
        const Models::LogicalAccess own(world.OwnRecordDepth(), random, Models::OwnRecordCloseRandoms);
        const Kernel::OwnCharacterRecord& record = world.OwnCharacter();
        const auto& keys = record.skillKeys[*chosenSlot];
        for (std::size_t at = 0; at < OptionKeyPlaces; ++at)
        {
            const std::uint8_t key = keys[at];
            if (key == NoKey)
                continue;
            if (key >= body.size())
                return Core::Unexpected(std::format("0x61c2e8: la tecla {:#x} del lugar {:#x} escribe fuera de los "
                                                    "24 bytes de la pila de 0x61c210",
                                                    key, at));
            body[key] = Kernel::OwnSkillByte(record, at);
        }
    }
    const Ui::GameUiState& ui = world.GameUi();
    std::uint8_t flags = body[FlagsByte];
    flags = static_cast<std::uint8_t>(flags | (ui.autoAttack ? AutoAttackOn : AutoAttackOff));
    flags = static_cast<std::uint8_t>(flags | (chat.noticeSound ? NoticeSoundOn : NoticeSoundOff));
    if (!chat.slidesOn)
        flags = static_cast<std::uint8_t>(flags | SlidesOff);
    body[FlagsByte] = flags;
    for (std::size_t slot = 0; slot < world.Hud().quickSlots.types.size(); ++slot)
        body[FirstQuickSlotByte + slot] = static_cast<std::uint8_t>(world.Hud().quickSlots.types[slot] & 0xff);
    // 0x61c3ad: the log's vtable + 0x38 (0x472010, +0x104), divided signed.
    std::uint8_t rows = static_cast<std::uint8_t>((chat.log.rows / RowsPerStep) & 0xff);
    if (ui.chatModes.placement == 0)
        rows = 0;
    // 0x61c3d3..0x61c3df: FLD of the float, FMUL by 10.0f and _ftol: the product is exact and is truncated.
    const auto alpha =
        static_cast<std::uint8_t>(static_cast<std::int32_t>(static_cast<double>(chat.log.alpha) * AlphaSteps) & 0xff);
    body[ChatWindowByte] = static_cast<std::uint8_t>(static_cast<std::uint8_t>(rows << NibbleShift) | alpha);
    return body;
}
} // namespace Client::Hud::Dialogs
