#include "Warehouse/WarehouseKeypad.h"

#include "Core/Windows1252.h"
#include "Warehouse/KeypadView.h"
#include "Warehouse/KeypadViewDrawing.h"
#include "Crt/Atoi.h"
#include "Core/Expected.h"
#include "Math/FloatConstants.h"
#include "Math/X87.h"
#include "Protocol/Session/Logout.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Render/SpriteBatch.h"
#include "Ui/GameHudContext.h"
#include "Ui/GameUiContext.h"
#include "Ui/GameWindowDrawing.h"
#include "Npc/NpcWindowState.h"
#include "Kernel/WindowLayouts.h"
#include "Kernel/WarehouseLock.h"
#include "Npc/NpcWindowSteps.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Ui/GameText.h"
#include "Ui/GameUiState.h"
#include "Ui/PanelRegistry.h"
#include "Ui/Widget.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Ui/ChatInput.h"
#include "Ui/WindowSends.h"
#include "Render/SpriteVertex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <optional>
#include <string_view>
#include <utility>

namespace Client::Warehouse
{
namespace
{
using Ui::WindowDrawing::KeepTheMeasure;
using Ui::WindowDrawing::SelectFont;

namespace Npc = Protocol::Npc;

constexpr Render::Color White{1.0f, 1.0f, 1.0f, 1.0f};

// 0x5e7c6d: 0x41ed10(0x19, 0, 0), the keys' sound.
constexpr Audio::SoundId KeySound = Sound::ButtonClickSound;
// 0x5e7d39 and 0x5e7e7e: the dialogs for four equal digits and for a different repeated password.
constexpr std::int32_t SameDigitsDialog = 0x87;
constexpr std::int32_t WrongRepeatDialog = 0x88;
// 0x5e7dfb and 0x5e7e62: the modes that follow 4 and 5.
constexpr std::int32_t RepeatPasswordMode = 5;
constexpr std::int32_t SetPasswordMode = 2;
// The 83's types for modes 2 and 3 (the mode minus 1, 0x5e7f0b and 0x5e8c80): CGWarehouseCheckPass sets the password
// with 1 and removes it with 2, both with the personal number.
constexpr std::uint8_t SetPasswordType = 1;
constexpr std::uint8_t RemovePasswordType = 2;

// The title is 690 plus the mode - 1 between 0 and 4 (0x76efa74 − 0x76bd1dc, over 300) and the prompts 695 to 697.
constexpr std::size_t FirstTitleText = 690;
constexpr std::int32_t LastTitleOffset = 4;
constexpr std::int32_t RepeatedTitleMode = 6;
constexpr std::size_t ChangeTitleText = 691;
constexpr std::size_t NumberPromptText = 697;
constexpr std::size_t RepeatPromptText = 696;
constexpr std::size_t PasswordPromptText = 695;

// 0x5e9cbb..0x5e9d4f: the typed bar, 52 (0x42500000) wide, or (digits − 4) · 13 (0x6b8834) + 52 (0x6ba060) with more
// than four, centered on 320 (0x6ba22c) with the half (0x6b882c). The asterisks (0x5e9d7b..0x5e9e12) after the byte at
// 0x78abb78, which nobody writes, start at (digits − _ftol(half − 320)).
constexpr float BarBaseWidth = 52.0f;
constexpr double BarDigitWidth = 13.0;
constexpr double BarCenter = 320.0;
constexpr double Half = Math::HalfAsDouble;

using Math::F32;
using Math::Truncate;

Core::Expected<std::string_view, std::string> TextOf(const Ui::GameHudContext& context, std::size_t index,
                                                     std::string_view where)
{
    return Ui::TextOrError(context.texts, index, where);
}

// 0x5e9c15..0x5e9c4e
std::size_t TitleOf(std::int32_t mode)
{
    if (mode == RepeatedTitleMode)
        return ChangeTitleText;
    return FirstTitleText + static_cast<std::size_t>(std::clamp(mode - 1, 0, LastTitleOffset));
}

// 0x5e9c70..0x5e9c96, the table at 0x5ea04c.
std::size_t PromptOf(std::int32_t mode)
{
    switch (mode)
    {
    case 2:
    case 3:
    case 6:
        return NumberPromptText;
    case 5:
        return RepeatPromptText;
    default:
        return PasswordPromptText;
    }
}

// 0x5e9ccc..0x5e9ceb: modes 2, 3 and 6 ask for the personal number.
std::int32_t DigitsOf(std::int32_t mode)
{
    return mode == 3 || mode == 2 || mode == 6 ? PersonalNumberDigits : PasswordDigits;
}

// strlen of 0x78ab9fc, which never runs past its array: nobody types more than seven.
std::size_t TypedLength(const std::array<std::uint8_t, 11>& typed)
{
    return static_cast<std::size_t>(std::ranges::find(typed, std::uint8_t{0}) - typed.begin());
}

// 0x6a0c01, the CRT's atoi, over the typed digits: only digits from the keys (0x7879fc8 goes from 0 to 9 once
// shuffled), so there are no spaces or sign; it stops at the 0.
std::int32_t TypedValue(const std::array<std::uint8_t, 11>& typed)
{
    return Crt::Atoi(std::string_view(reinterpret_cast<const char*>(typed.data()), typed.size()));
}

Protocol::Npc::WarehouseNumber NumberOf(std::span<const std::uint8_t> bytes)
{
    Protocol::Npc::WarehouseNumber number{};
    for (std::size_t at = 0; at < number.size(); ++at)
        number[at] = static_cast<std::byte>(bytes[at]);
    return number;
}

// 0x5e7d80..0x5e9a88: the OK with all the digits and not four equal, by the mode it had (already at 0).
Core::Expected<void, std::string> Confirm(const Ui::GameUiContext& context, Ui::PanelRegistry& panels,
                                          Client::Npc::NpcWindowState& npc, std::int32_t mode)
{
    const auto typed = NumberOf(context.world.WarehouseLock().typedNumber);
    switch (mode)
    {
    case 2:
        // 0x5e7e90..0x5e854d.
        return Ui::SendInC3(context, Npc::WriteWarehousePassword(SetPasswordType, npc.warehousePassword, typed),
                            "0x5e7e90: el C1 10 83 01");
    case 3:
        // 0x5e8c02..0x5e931a: the type is the mode minus 1 (0x5e8c80) and the password, 0 (0x5e8d78).
        return Ui::SendInC3(context, Npc::WriteWarehousePassword(RemovePasswordType, 0, typed),
                            "0x5e8c02: el C1 10 83 02");
    case 4:
        // 0x5e7d80..0x5e7e1e: the typed digits to 0x78aba07, the keypad shuffled as in 0x5e7aa0 and the mode at 5.
        std::ranges::copy_n(context.world.WarehouseLock().typedNumber.begin(),
                            static_cast<std::ptrdiff_t>(npc.newPassword.size()), npc.newPassword.begin());
        Client::Npc::OpenTheKeypad(context.world, context.random, RepeatPasswordMode);
        return {};
    case 5:
        // 0x5e7e23..0x5e7e8b: a four-byte memcmp; when equal, its atoi in 0x78abb24, the typed digits at 0 and the mode
        // at 2, without shuffling.
        if (!std::ranges::equal(std::span(context.world.WarehouseLock().typedNumber).first(npc.newPassword.size()),
                                npc.newPassword))
        {
            Ui::PushDialog(context.world.Dialogs(), WrongRepeatDialog);
            return {};
        }
        npc.warehousePassword =
            static_cast<std::uint16_t>(TypedValue(context.world.WarehouseLock().typedNumber) & 0xffff);
        context.world.WarehouseLock().typedNumber.fill(0);
        context.world.GameUi().field78abb20 = SetPasswordMode;
        return {};
    case 6:
    {
        // 0x5e8552..0x5e86ee: C1 03 31 in the clear, without rand(); 0x5e86f4..0x5e8701: 0x657a90; 0x5e8706..: the 99.
        if (auto sent = Ui::SendToTheNpcWindow(context, Protocol::Session::WriteWindowClose(), "0x5e8552: el C1 03 31");
            !sent.HasValue())
            return sent;
        if (auto closed = panels.CloseAll(); !closed.HasValue())
            return closed;
        return Ui::SendInC3(context, Npc::WritePersonalNumber(typed), "0x5e8706: el C1 0D 99");
    }
    default:
    {
        // 0x5e931c..0x5e9a88 (mode 1 and the modes outside 2..6): the type is the mode minus 1 (0x5e939a), the password
        // the atoi of the typed digits (0x5e9491) and the number, the first ten bytes of the chat message buffer
        // (0x7798bf8, 0x5e95b1..0x5e95d2; Q-C924).
        const auto chat = std::as_bytes(std::span(context.world.ChatInput().messageBuffer));
        Protocol::Npc::WarehouseNumber number{};
        std::ranges::copy_n(chat.begin(), static_cast<std::ptrdiff_t>(number.size()), number.begin());
        const auto type = static_cast<std::uint8_t>((mode - 1) & 0xff);
        const auto password =
            static_cast<std::uint16_t>(TypedValue(context.world.WarehouseLock().typedNumber) & 0xffff);
        return Ui::SendInC3(context, Npc::WriteWarehousePassword(type, password, number), "0x5e931c: el C1 10 83");
    }
    }
}

// 0x5e7c69..0x5e9a88: the key with the click.
Core::Expected<void, std::string> PressTheKey(const Ui::GameUiContext& context, Ui::PanelRegistry& panels,
                                              Client::Npc::NpcWindowState& npcWindows, std::int32_t key)
{
    Kernel::WarehouseLock& lock = context.world.WarehouseLock();
    auto& typed = lock.typedNumber;
    const std::int32_t mode = context.world.GameUi().field78abb20;
    const auto digits = static_cast<std::size_t>(DigitsOf(mode));
    // 0x41ed10(0x19, 0, 0) (CL10).
    context.world.RequestSound(KeySound);
    const std::size_t length = TypedLength(typed);
    switch (key)
    {
    case KeypadEraseKey:
        // 0x5e9a8a..0x5e9aa7: the last byte at 0.
        if (length != 0)
            typed[length - 1] = 0;
        return {};
    case KeypadCancelKey:
        // 0x5e7cea.
        context.world.GameUi().field78abb20 = 0;
        return {};
    case KeypadOkKey:
    {
        // 0x5e7cf9..0x5e7d0a: with another length, nothing.
        if (length != digits)
            return {};
        // 0x5e7d10..0x5e7d5b: four equal digits, only where four are asked for.
        if (digits == PasswordDigits && typed[0] == typed[1] && typed[2] == typed[3] && typed[1] == typed[2])
        {
            typed.fill(0);
            Ui::PushDialog(context.world.Dialogs(), SameDigitsDialog);
            return {};
        }
        // 0x5e7d60..0x5e7d79: the mode at 0 before the table.
        context.world.GameUi().field78abb20 = 0;
        return Confirm(context, panels, npcWindows, mode);
    }
    default:
        break;
    }
    // 0x5e7c88..0x5e7ce5: with fewer digits than the mode's, wsprintfA("%d") of the signed word and strcat.
    if (length >= digits)
        return {};
    const std::string number = std::format("{}", static_cast<std::int16_t>(lock.keypad[static_cast<std::size_t>(key)]));
    // The error leaves out the digit: it is part of the password.
    if (length + number.size() >= typed.size())
        return Core::Unexpected(std::format("0x5e7cdc: el strcat de {} bytes después de {} pasa los {} de 0x78ab9fc",
                                            number.size(), length, typed.size()));
    std::ranges::copy(number, typed.begin() + static_cast<std::ptrdiff_t>(length));
    typed[length + number.size()] = 0;
    return {};
}
} // namespace

std::int32_t KeypadKeyAt(const Kernel::KeypadLayout& layout, std::int32_t mouseX, std::int32_t mouseY)
{
    const auto on = [mouseX, mouseY](const Kernel::LayoutBox& box) {
        return box.left <= mouseX && mouseX < box.left + box.width && box.top <= mouseY &&
               mouseY < box.top + box.height;
    };
    for (std::size_t key = 0; key < layout.keys.size(); ++key)
    {
        if (on(layout.keys[key]))
            return static_cast<std::int32_t>(key);
    }
    if (on(layout.ok))
        return KeypadOkKey;
    if (on(layout.cancel))
        return KeypadCancelKey;
    return NoKeypadKey;
}

Core::Expected<bool, std::string> StepTheKeypad(const Ui::GameUiContext& context, Ui::PanelRegistry& panels,
                                                Client::Npc::NpcWindowState& npcWindows)
{
    if (context.world.GameUi().field78abb20 == 0)
        return false;
    Kernel::MouseState& mouse = context.world.Mouse();
    const std::int32_t key = KeypadKeyAt(context.world.GameUi().npcLayouts.keypad, context.mouseX, context.mouseY);
    if (mouse.pendingClick)
    {
        if (key >= 0)
        {
            if (auto pressed = PressTheKey(context, panels, npcWindows, key); !pressed.HasValue())
                return Core::Unexpected(std::move(pressed).Error());
        }
        // 0x5e9aad..0x5e9ab8: reads the click again.
        if (mouse.pendingClick)
            npcWindows.keypadPressed = 1;
    }
    // 0x5e9abf..0x5e9ae1.
    if (mouse.releasedClick)
        npcWindows.keypadPressed = 0;
    mouse.pendingClick = false;
    mouse.leftHeld = false;
    return true;
}

namespace
{
// A text of the heading as the view holds it, and its measure in the globals, as drawing it did.
Core::Expected<void, std::string> FillTheLine(Ui::GameHudContext& context, std::size_t index, std::string_view where,
                                              std::string& into)
{
    auto text = TextOf(context, index, where);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    into = Core::DecodeWindows1252(text.Value());
    KeepTheMeasure(context, text.Value(), 0);
    return {};
}

void FillTheTypedNumber(Ui::GameHudContext& context, std::int32_t mode, KeypadView& view)
{
    const std::int32_t digits = DigitsOf(mode);
    view.barWidth = BarBaseWidth;
    if (digits > PasswordDigits)
        view.barWidth =
            F32(static_cast<double>(digits - PasswordDigits) * BarDigitWidth + static_cast<double>(BarBaseWidth));
    const float half = F32(static_cast<double>(view.barWidth) * Half);
    view.barLeft = F32(BarCenter - static_cast<double>(half));
    view.starsLeft = digits - Truncate(static_cast<double>(half) - BarCenter);
    view.stars = std::string(TypedLength(context.world.WarehouseLock().typedNumber), '*');
    context.hud.textColors = KeypadTypedColors;
    SelectFont(context, KeypadNumberFont);
    KeepTheMeasure(context, view.stars, 0);
}

// The eleven keys: the colors and the measure the last one leaves stay in the DC.
void FillTheKeys(Ui::GameHudContext& context, const Client::Npc::NpcWindowState& npc, std::int32_t hovered,
                 KeypadView& view)
{
    for (std::size_t at = 0; at < view.keys.size(); ++at)
    {
        const auto key = static_cast<std::int32_t>(at);
        KeyView& shown = view.keys[at];
        if (hovered == key)
            shown.look = npc.keypadPressed != 0 ? KeyLook::Pressed : KeyLook::Hovered;
        context.hud.textColors.text = hovered == key ? KeypadHoveredKeyColors.text : KeypadKeyColors.text;
        if (key == KeypadEraseKey)
            continue;
        // wsprintfA("%d") of the signed word (movsx).
        shown.digit = std::format("{}", static_cast<std::int16_t>(context.world.WarehouseLock().keypad[at]));
        context.hud.textColors.background = KeypadKeyColors.background;
        KeepTheMeasure(context, shown.digit, 0);
    }
}

Core::Expected<void, std::string> FillTheKeypad(Ui::GameHudContext& context, const Client::Npc::NpcWindowState& npc,
                                                const Kernel::KeypadLayout& layout, KeypadView& view)
{
    const std::int32_t mode = context.world.GameUi().field78abb20;
    const std::int32_t hovered = KeypadKeyAt(layout, context.mouse.x, context.mouse.y);
    SelectFont(context, KeypadHeadingFont);
    context.hud.textColors = KeypadHeadingColors;
    if (auto title = FillTheLine(context, TitleOf(mode), "0x5e9c63", view.title); !title.HasValue())
        return title;
    if (auto prompt = FillTheLine(context, PromptOf(mode), "0x5e9cab", view.prompt); !prompt.HasValue())
        return prompt;
    FillTheTypedNumber(context, mode, view);
    FillTheKeys(context, npc, hovered, view);
    view.okHovered = hovered == KeypadOkKey;
    view.cancelHovered = hovered == KeypadCancelKey;
    return {};
}
} // namespace

Core::Expected<void, std::string> DrawTheKeypad(Ui::GameHudContext& context,
                                                const Client::Npc::NpcWindowState& npcWindows, const KeypadPorts* ports)
{
    if (context.world.GameUi().field78abb20 == 0)
        return {};
    Kernel::KeypadLayout& layout = context.world.GameUi().npcLayouts.keypad;
    KeypadView view;
    if (auto filled = FillTheKeypad(context, npcWindows, layout, view); !filled.HasValue())
        return filled;
    if (ports == nullptr || !ports->show)
        DrawTheKeypadView(context, view);
    else if (const std::optional<Kernel::KeypadLayout> placed = ports->show(view))
        layout = *placed;
    // What the ported keypad left for the next piece: white.
    context.sprites.SetColor(White);
    return {};
}
} // namespace Client::Warehouse
