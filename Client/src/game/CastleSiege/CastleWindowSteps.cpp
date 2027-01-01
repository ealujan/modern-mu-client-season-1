#include "CastleSiege/CastleWindows.h"

#include "Core/Expected.h"
#include "CastleSiege/CastleReceiveContext.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Protocol/CastleSiege/CastleSiege.h"
#include "Protocol/Npc/NpcWindows.h"
#include "Models/LogicalAccess.h"
#include "CastleSiege/In/CastleSiegeReceive.h"
#include "CastleSiege/CastleWindowSupport.h"
#include "Chat/GameMessages.h"
#include "Ui/GameKeys.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/GameUiContext.h"
#include "Kernel/MouseState.h"
#include "Kernel/WorldState.h"
#include "Kernel/WindowLayouts.h"
#include "CastleSiege/CastleSiegeState.h"
#include "Ui/ChatLogWindow.h"
#include "Ui/ChatInput.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowBase.h"
#include "Ui/PanelDialog.h"
#include "Ui/PanelRegistry.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Ui/WindowZones.h"
#include "CastleSiege/CastleWindowView.h"
#include "Audio/SoundId.h"
#include "Sound/SoundIds.h"
#include "Ui/GameUiState.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <utility>

namespace Client::CastleSiege
{
namespace
{
namespace Castle = Protocol::CastleSiege;
using CastleUi::Send;
constexpr Audio::SoundId ClickSound = Sound::ButtonClickSound;
constexpr std::int32_t ListTab = 2;

bool Hit(const Ui::GameUiContext& context, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
{
    return Ui::MouseInRect(context.mouseX, context.mouseY, x, y, w, h, 1);
}

// The zone of the window's document, or the original's rectangle.
Ui::Rect Zone(const CastleStates& states, CastleLayer layer, std::string_view zone, int index, Ui::Rect original)
{
    return Ui::ZoneOr(states.castle.windowZones.at(static_cast<std::size_t>(layer)), zone, index, original);
}

bool Hit(const Ui::GameUiContext& context, const Ui::Rect& box)
{
    return Hit(context, box.x, box.y, box.width, box.height);
}

void Cover(const Ui::GameUiContext& context, const Ui::Rect& window)
{
    if (Hit(context, window))
        context.world.GameUi().mouseOnUi = 1;
}

Ui::Rect WindowAt(std::int32_t x, std::int32_t y)
{
    return {.x = x, .y = y, .width = CastleUi::WindowWidth, .height = CastleUi::WindowHeight};
}

Ui::Rect CloseAt(std::int32_t x)
{
    return {.x = x, .y = CastleUi::CloseY, .width = CastleUi::CloseSize, .height = CastleUi::CloseSize};
}

bool Click(const Ui::GameUiContext& context, Ui::OldButton& button)
{
    return Ui::ClickTheButton(button, Ui::OldWindowGlobalsOf(context.world), context.mouseX, context.mouseY);
}

Core::Expected<void, std::string> Close(const Ui::GameUiContext& context, Ui::PanelId id, const Ui::Rect& button)
{
    if (!context.world.Mouse().pendingClick || !Hit(context, button))
        return {};
    Kernel::UseTheButtonsClick(context.world.Mouse());
    context.world.RequestSound(ClickSound);
    // The button calls the window's logical destructor, not the wrapper that also closes its companions.
    Ui::PanelRegistry panels(context);
    auto closed = panels.CloseByMask(id);
    if (!closed.HasValue())
        return Core::Unexpected(std::move(closed).Error());
    return {};
}

// 0x64c0b0.
Core::Expected<void, std::string> RegistrationAction(const Ui::GameUiContext& context, const CastleStates& states)
{
    auto& world = context.world;
    auto& window = states.castle.registration;
    if (window.state == 1)
    {
        if (world.Hero().guildStatus != CastleUi::Master || window.registered != 0 || !Click(context, window.button))
            return {};
        if (CastleUi::HeroCanRegister(world, context.random))
            return Send(context, Castle::WriteRegister());
        auto popup = CastleUi::PopupAt(context, states.chat, {0x7725c78, 0x7725da4}, Ui::PanelDialogOwner::None,
                                       Ui::PanelDialogOk);
        if (!popup.HasValue())
            return Core::Unexpected(std::move(popup).Error());
    }
    else if (window.state == 3 && Click(context, window.button))
    {
        const auto slot = CastleUi::FirstMark(world, context.random, world.OwnRecordDepth());
        if (slot != -1)
            return Send(context, Castle::WriteRegisterMark(static_cast<std::uint8_t>(slot)));
    }
    return {};
}

void StepList(const Ui::GameUiContext& context, Ui::OldList& list, std::deque<CastleSiege::CastleGuildRow>& rows)
{
    auto& ui = context.world.GameUi();
    ui.capture = list.base.id;
    while (!list.base.queue.empty())
    {
        list.base.current = std::move(list.base.queue.front());
        list.base.queue.pop_front();
        Ui::HandleTheListMessage(list, rows.size());
    }
    Ui::OldListGlobals globals{.leftClick = context.world.Mouse().pendingClick,
                               .wheel = ui.wheel,
                               .capture = ui.capture,
                               .focusedList = ui.focusedList,
                               .mouseOnUi = ui.mouseOnUi,
                               .sound = context.world.LastSoundId(),
                               .drawn = context.world.OldWindows().drawn != 0,
                               .modal = context.world.OldWindows().modal,
                               .soundRequest = [&world = context.world](Audio::SoundId sound)
                               { world.RequestSound(sound); }};
    Ui::OldListView view{.mouseX = context.mouseX, .mouseY = context.mouseY, .keyDown = [&context](std::uint8_t key) {
                             return context.input.IsDown(key == 0x26 ? Input::Key::Up : Input::Key::Down);
                         }};
    if (Ui::PassesTheRegistryWindowGate(list.base, ui, context.mouseX, context.mouseY))
        static_cast<void>(Ui::StepTheListMouse(
            list, rows.size(), globals, view,
            [&](std::int32_t row, std::size_t at)
            {
                const auto width =
                    static_cast<std::int32_t>(static_cast<float>(list.base.width) - list.thumbWidth + 1.0f);
                if (Hit(context, list.base.x, Ui::ListRowY(list, rows.size(), row) - 3, width, 13) &&
                    context.world.Mouse().pendingClick)
                {
                    Ui::SelectInTheList(list, rows.size(), list.scroll + row + 1);
                    const std::uint32_t next = static_cast<std::uint32_t>(rows[at].toggled) + 1u;
                    rows[at].toggled = std::bit_cast<std::int32_t>(next) % 2;
                    context.world.Mouse().pendingClick = false;
                }
                return 1;
            }));
    ui.capture = 0;
    if (Ui::KeyEdge(ui, context.input, Ui::PageUpKey))
        Ui::ScrollTheList(list, rows.size(), -list.rows);
    if (Ui::KeyEdge(ui, context.input, Ui::PageDownKey))
        Ui::ScrollTheList(list, rows.size(), list.rows);
}

// 0x64d090: the list tab's list by the siege's state; in the other states the tab has none.
bool ShowsTheSiegeGuilds(const SiegeRegistrationWindow& window)
{
    return window.state == 1 || window.state == 3;
}

bool ShowsTheRegisteredGuilds(const SiegeRegistrationWindow& window)
{
    return window.state == 5 || window.state == 6;
}

// 0x64d090.
Core::Expected<void, std::string> RegistrationList(const Ui::GameUiContext& context, const CastleStates& states)
{
    auto& window = states.castle.registration;
    if (ShowsTheSiegeGuilds(window))
        StepList(context, window.siegeGuildList, window.siegeGuilds);
    else if (ShowsTheRegisteredGuilds(window))
        StepList(context, window.registeredGuildList, window.registeredGuilds);
    if (!Click(context, window.button))
        return {};
    auto popup = CastleUi::PopupAt(context, states.chat, {0x772ad54}, Ui::PanelDialogOwner::CastleGiveUp,
                                   Ui::PanelDialogConfirm);
    if (!popup.HasValue())
        return Core::Unexpected(std::move(popup).Error());
    return {};
}

// 0x64d350.
Core::Expected<void, std::string> StepRegistration(const Ui::GameUiContext& context, const CastleStates& states)
{
    auto& window = states.castle.registration;
    Cover(context, Zone(states, CastleLayer::Registration, "ventana", -1, WindowAt(window.x, window.y)));
    if (context.world.Mouse().leftHeld)
    {
        for (std::int32_t tab = 0; tab < 3; ++tab)
        {
            if (window.tab == tab ||
                !Hit(context, Zone(states, CastleLayer::Registration, "solapa-clic", tab,
                                   {.x = window.x + 15 + 54 * tab, .y = window.y + 91, .width = 54, .height = 16})))
                continue;
            if (tab == ListTab)
            {
                Core::Expected<void, std::string> sent;
                if (window.state == 1 || window.state == 3)
                    sent = Send(context, Castle::WriteSiegeGuildListRequest());
                else if (window.state == 5 || window.state == 6)
                    sent = Send(context, Castle::WriteRegisteredGuildListRequest());
                if (!sent.HasValue())
                    return sent;
            }
            window.tab = tab;
            break;
        }
    }
    if (window.tab == 1)
    {
        if (auto action = RegistrationAction(context, states); !action.HasValue())
            return action;
    }
    else if (window.tab == ListTab)
    {
        if (auto list = RegistrationList(context, states); !list.HasValue())
            return list;
    }
    return Close(context, Ui::CastleSiegePanel, Zone(states, CastleLayer::Registration, "cerrar", -1, CloseAt(475)));
}

Core::Expected<void, std::string> EnterHunt(const Ui::GameUiContext& context, const CastleStates& states,
                                            PanelDialogAnswerer answer)
{
    auto& world = context.world;
    auto& window = states.castle.huntZone;
    if (window.mode != 1)
    {
        if (auto sent = Send(context, Castle::WriteHuntZoneEntry(window.fee)); !sent.HasValue())
            return sent;
        Ui::PanelRegistry panels(context);
        auto closed = panels.CloseByMask(Ui::SecondCastleSiegePanel);
        if (!closed.HasValue())
            return Core::Unexpected(std::move(closed).Error());
    }
    else
    {
        const Models::LogicalAccess access(world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        if (window.allowed != 0 && world.OwnCharacter().zen > window.fee)
        {
            if (auto sent = Send(context, Castle::WriteHuntZoneEntry(window.fee)); !sent.HasValue())
                return sent;
        }
        else
        {
            if (auto cancelled = CastleUi::CancelPopup(world, CastleUi::SenderOf(context), answer);
                !cancelled.HasValue())
                return cancelled;
            auto popup = window.allowed == 1 ? CastleUi::PopupAt(context, states.chat, {0x7734480, 0x77345ac},
                                                                 Ui::PanelDialogOwner::None, Ui::PanelDialogOk, 1)
                                             : CastleUi::PopupAt(context, states.chat, {0x7734480},
                                                                 Ui::PanelDialogOwner::None, Ui::PanelDialogOk, 1);
            if (!popup.HasValue())
                return Core::Unexpected(std::move(popup).Error());
        }
    }
    Kernel::UseTheButtonsClick(world.Mouse());
    return {};
}

// 0x648a30.
Core::Expected<void, std::string> StepHunt(const Ui::GameUiContext& context, const CastleStates& states,
                                           PanelDialogAnswerer answer)
{
    auto& window = states.castle.huntZone;
    if (window.mode == 0)
        return {};
    Cover(context, Zone(states, CastleLayer::Hunt, "ventana", -1, WindowAt(window.x, window.y)));
    if (window.mode == 3)
    {
        if (context.world.Mouse().pendingClick &&
            Hit(context, Zone(states, CastleLayer::Hunt, "casilla-clic", -1,
                              {.x = window.x + 20, .y = window.y + 115, .width = 150, .height = 24})))
        {
            Kernel::UseTheButtonsClick(context.world.Mouse());
            if (auto sent = Send(context, Castle::WriteHuntZoneGate(static_cast<std::uint8_t>(window.allowed ^ 1u)));
                !sent.HasValue())
                return sent;
        }
        if (Click(context, window.commit))
        {
            Kernel::UseTheButtonsClick(context.world.Mouse());
            if (auto sent = Send(context, Castle::WriteTaxRate(3, static_cast<std::uint32_t>(window.editedFee)));
                !sent.HasValue())
                return sent;
        }
        if (Click(context, window.plus))
        {
            Kernel::UseTheButtonsClick(context.world.Mouse());
            window.editedFee = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(window.editedFee) +
                                                           static_cast<std::uint32_t>(window.step));
            if (window.editedFee > window.max)
                window.editedFee = window.max;
        }
        if (Click(context, window.minus))
        {
            Kernel::UseTheButtonsClick(context.world.Mouse());
            window.editedFee = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(window.editedFee) -
                                                           static_cast<std::uint32_t>(window.step));
            if (window.editedFee < 0)
                window.editedFee = 0;
        }
    }
    if (Click(context, window.enter))
        return EnterHunt(context, states, answer);
    return Close(context, Ui::SecondCastleSiegePanel, Zone(states, CastleLayer::Hunt, "cerrar", -1, CloseAt(475)));
}

// 0x6691c0, the tabs; 0x661b60 cancels the window's own dialog.
Core::Expected<void, std::string> SeniorTabs(const Ui::GameUiContext& context, const CastleStates& states,
                                             PanelDialogAnswerer answer)
{
    auto& window = states.castle.senior;
    auto& tab = context.world.Panels().delegated.castleSiegeListMode;
    const bool busy = Ui::CastleSeniorBusy(context.world);
    for (std::int32_t next = 0; next < 4; ++next)
    {
        const Ui::Rect art{.x = window.x + 15 + 40 * next, .y = window.y + 50, .width = 40, .height = 16};
        if (tab == next || (busy && next != 3) ||
            !Hit(context, Zone(states, CastleLayer::Senior, "solapa-clic", next, art)))
            continue;
        if (next == 2)
        {
            auto permission = CastleUi::HeroCanEditTaxes(context.world);
            if (!permission.HasValue())
                return Core::Unexpected(std::move(permission).Error());
            if (!permission.Value())
                continue;
            auto& data = states.castle.data;
            data.SetU32(CastleSiege::StoreTaxAt, data.U32(CastleSiege::ServerStoreTaxAt));
            data.SetU32(CastleSiege::ChaosTaxAt, data.U32(CastleSiege::ServerChaosTaxAt));
        }
        tab = next;
        if (Ui::PanelDialogHandle(context.world.Panels().delegated.panelDialog) == window.dialogId)
        {
            if (auto cancelled = CastleUi::CancelPopup(context.world, CastleUi::SenderOf(context), answer);
                !cancelled.HasValue())
                return cancelled;
            window.dialogId = 0;
        }
        Ui::PanelRegistry panels(context);
        if (next != 3)
        {
            if (auto closed = panels.Close(Ui::InventoryPanel); !closed.HasValue())
                return Core::Unexpected(std::move(closed).Error());
        }
        else
        {
            context.world.Mouse().pendingClick = false;
            if (Ui::HeroCanCraftAtTheCastle(context.world))
            {
                const Kernel::LayoutBox& craft = context.world.GameUi().npcLayouts.castleCraft.window;
                context.world.GameUi().npcWindowX = craft.left;
                context.world.GameUi().npcWindowY = craft.top;
                if (auto opened = panels.Open(Ui::InventoryPanel); !opened.HasValue())
                    return Core::Unexpected(std::move(opened).Error());
            }
        }
        break;
    }
    return {};
}

Core::Expected<void, std::string> SeniorNpcDialog(const Ui::GameUiContext& context, const CastleStates& states,
                                                  bool statue, std::int32_t action)
{
    auto& data = states.castle.data;
    const auto selected = data.U32(statue ? CastleSiege::SelectedStatueAt : CastleSiege::SelectedGateAt);
    const auto at =
        (statue ? CastleSiege::FirstStatueAt : CastleSiege::FirstGateAt) + selected * CastleSiege::NpcRecordBytes;
    if (!CastleSiege::CastleData::Holds(at, CastleSiege::NpcRecordBytes))
        return Core::Unexpected(std::string("la ventana Senior lee el registro elegido fuera de 0x7d5c504..0x7d5c658"));
    const bool alive = data.bytes.at(at + CastleSiege::RecordAlive - CastleSiege::CastleDataBase) != 0;
    constexpr std::array<std::uint32_t, 4> GateTexts{0x772eb70, 0x772f020, 0x772f14c, 0};
    constexpr std::array<std::uint32_t, 4> StatueTexts{0x7733094, 0x7733418, 0x7733544, 0x7733670};
    constexpr std::array<Ui::PanelDialogOwner, 4> GateOwners{
        Ui::PanelDialogOwner::CastleGate, Ui::PanelDialogOwner::CastleGateLife, Ui::PanelDialogOwner::CastleGateDefense,
        Ui::PanelDialogOwner::None};
    constexpr std::array<Ui::PanelDialogOwner, 4> StatueOwners{
        Ui::PanelDialogOwner::CastleStatue, Ui::PanelDialogOwner::CastleStatueLife,
        Ui::PanelDialogOwner::CastleStatueDefense, Ui::PanelDialogOwner::CastleStatueRecovery};
    auto first = CastleUi::Text(
        context.texts, action == 0 && alive ? (statue ? 0x77331c0 : 0x772ec9c)
                                            : (statue ? StatueTexts : GateTexts)[static_cast<std::size_t>(action)]);
    auto second = CastleUi::Text(context.texts, action == 0 ? 0x77338c8 : 0x772edc8);
    auto last = CastleUi::Text(context.texts, action == 0 && !alive ? 0x77332ec : 0x772eef4);
    if (!first.HasValue())
        return Core::Unexpected(std::move(first).Error());
    if (!second.HasValue())
        return Core::Unexpected(std::move(second).Error());
    if (!last.HasValue())
        return Core::Unexpected(std::move(last).Error());
    if (action == 0)
        second.Value() = Crt::Sprintf(second.Value(), CastleUi::NpcCost(data, at));
    else
    {
        const auto type = data.U32(at + CastleSiege::RecordType);
        const std::int32_t tier =
            action == 1
                ? CastleSiege::LifeLevelOf(type, std::bit_cast<std::int32_t>(data.U32(at + CastleSiege::RecordMaxLife)))
            : action == 2 ? CastleUi::DefenseLevel(data, at)
                          : CastleUi::RecoveryLevel(data, at);
        const auto requirement = statue ? (tier == 0 ? 3 : tier == 1 ? 5 : 7) : (tier == 0 ? 2 : tier == 1 ? 3 : 4);
        const auto zen = action == 1 ? 1000000 : action == 2 ? 3000000 : 5000000;
        second.Value() = Crt::Sprintf(second.Value(), requirement, zen);
    }
    const std::array<std::string, 3> lines{std::move(first).Value(), std::move(second).Value(),
                                           std::move(last).Value()};
    const auto owner = (statue ? StatueOwners : GateOwners)[static_cast<std::size_t>(action)];
    auto popup = CastleUi::Popup(context, states.chat, lines, owner, Ui::PanelDialogConfirm);
    if (!popup.HasValue())
        return Core::Unexpected(std::move(popup).Error());
    states.castle.senior.dialogId = popup.Value();
    return {};
}

// 0x663b20 (the gates) and 0x666190 (the statues).
Core::Expected<void, std::string> SeniorNpcs(const Ui::GameUiContext& context, const CastleStates& states, bool statue)
{
    constexpr std::array<Ui::Point, 6> Gates{{{532, 122}, {514, 170}, {550, 170}, {498, 222}, {532, 222}, {566, 222}}};
    constexpr std::array<Ui::Point, 4> Statues{{{532, 107}, {532, 152}, {514, 197}, {550, 197}}};
    const Ui::Rect plan{.x = 465, .y = 87, .width = 160, .height = 165};
    if (context.world.Mouse().pendingClick && Hit(context, Zone(states, CastleLayer::Senior, "plano-clic", -1, plan)))
    {
        const std::size_t count = statue ? Statues.size() : Gates.size();
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& point = statue ? Statues[i] : Gates[i];
            const Ui::Rect art{.x = point.x, .y = point.y, .width = 24, .height = 24};
            if (Hit(context, Zone(states, CastleLayer::Senior, statue ? "estatua-clic" : "puerta-clic",
                                  static_cast<int>(i), art)))
            {
                states.castle.data.SetU32(statue ? CastleSiege::SelectedStatueAt : CastleSiege::SelectedGateAt,
                                          static_cast<std::uint32_t>(i));
                break;
            }
        }
    }
    auto& buttons = states.castle.senior.buttons;
    const std::int32_t count = statue ? 4 : 3;
    for (std::int32_t action = 0; action < count; ++action)
    {
        if (Click(context, buttons[static_cast<std::size_t>(action)]))
            return SeniorNpcDialog(context, states, statue, action);
    }
    return {};
}

// 0x668100.
Core::Expected<void, std::string> SeniorTaxes(const Ui::GameUiContext& context, const CastleStates& states)
{
    auto& window = states.castle.senior;
    if (Click(context, window.buttons[4]))
    {
        auto chaos = CastleUi::Text(context.texts, 0x772fd04);
        auto store = CastleUi::Text(context.texts, 0x772fe30);
        auto confirm = CastleUi::Text(context.texts, 0x772ff5c);
        if (!chaos.HasValue())
            return Core::Unexpected(std::move(chaos).Error());
        if (!store.HasValue())
            return Core::Unexpected(std::move(store).Error());
        if (!confirm.HasValue())
            return Core::Unexpected(std::move(confirm).Error());
        const std::array<std::string, 3> lines{
            Crt::Sprintf(chaos.Value(), states.castle.data.U32(CastleSiege::ChaosTaxAt)),
            Crt::Sprintf(store.Value(), states.castle.data.U32(CastleSiege::StoreTaxAt)), std::move(confirm).Value()};
        auto popup =
            CastleUi::Popup(context, states.chat, lines, Ui::PanelDialogOwner::CastleTaxes, Ui::PanelDialogConfirm);
        if (!popup.HasValue())
            return Core::Unexpected(std::move(popup).Error());
        window.dialogId = popup.Value();
    }
    else if (Click(context, window.buttons[5]))
    {
        auto& dialog = context.world.Panels().delegated.panelDialog;
        dialog.inputWidth = 70;
        dialog.inputMaxChars = 8;
        dialog.inputFilter = 1;
        auto popup = CastleUi::PopupAt(context, states.chat, {0x77302e0, 0x77301b4}, Ui::PanelDialogOwner::CastleMoney,
                                       Ui::PanelDialogTextField | Ui::PanelDialogYesNo);
        if (!popup.HasValue())
            return Core::Unexpected(std::move(popup).Error());
        window.dialogId = popup.Value();
        // Shared EDIT plumbing: the answer reads it before CloseThePanelDialog clears it.
        dialog.closeField = [&world = context.world]()
        {
            auto& input = world.ChatInput();
            input.dialogEdit.text.Clear();
            input.dialogEdit.compositionText.clear();
            input.dialogEdit.compositionStart = 0;
            input.dialogEdit.compositionLength = 0;
            // The shared helper models the focus loss when hiding the HWND; 0x660350 does not call SetFocusGame.
            Ui::ShowTheDialogField(input, Ui::HiddenWindow);
            input.messageLength = 0;
            world.ChatInput().dialogFieldLimit = 10;
        };
    }
    return {};
}

bool HasCraftSpace(const Kernel::WorldState& world)
{
    // 0x5fd200: the 4×5 rectangle in 8×8; type==−1 defines each free cell, not occupied.
    const auto& cells = world.Inventory().cells;
    for (std::size_t row = 0; row <= 3; ++row)
    {
        for (std::size_t column = 0; column <= 4; ++column)
        {
            bool free = true;
            for (std::size_t y = 0; y < 5 && free; ++y)
                for (std::size_t x = 0; x < 4; ++x)
                    if (cells[(row + y) * 8 + column + x].id != 0xffff)
                        free = false;
            if (free)
                return true;
        }
    }
    return false;
}

// 0x6689f0.
Core::Expected<void, std::string> SeniorCraft(const Ui::GameUiContext& context, const CastleStates& states)
{
    if (!Ui::HeroCanCraftAtTheCastle(context.world) || !Click(context, states.castle.senior.buttons[6]))
        return {};
    if (HasCraftSpace(context.world))
        return Send(context, Protocol::Npc::WriteChaosMix(0x12));
    auto text = CastleUi::Text(context.texts, 0x7735740);
    if (!text.HasValue())
        return Core::Unexpected(std::move(text).Error());
    if (context.measure == nullptr)
        return Core::Unexpected(std::string("0x555190: el aviso de espacio del castillo sin medidor"));
    return Chat::AddGameMessage(context.world, states.chat, *context.measure, context.screen, {}, text.Value(), 2);
}

// 0x6691c0.
Core::Expected<void, std::string> StepSenior(const Ui::GameUiContext& context, const CastleStates& states,
                                             PanelDialogAnswerer answer)
{
    const auto& window = states.castle.senior;
    Cover(context, Zone(states, CastleLayer::Senior, "ventana", -1, WindowAt(window.x, window.y)));
    if (Ui::PanelDialogHandle(context.world.Panels().delegated.panelDialog) != 0)
        return {};
    if (context.world.Mouse().leftHeld)
    {
        if (auto tabs = SeniorTabs(context, states, answer); !tabs.HasValue())
            return tabs;
    }
    Core::Expected<void, std::string> stepped;
    switch (context.world.Panels().delegated.castleSiegeListMode)
    {
    case 0:
        stepped = SeniorNpcs(context, states, false);
        break;
    case 1:
        stepped = SeniorNpcs(context, states, true);
        break;
    case 2:
        stepped = SeniorTaxes(context, states);
        break;
    case 3:
        stepped = SeniorCraft(context, states);
        break;
    default:
        break;
    }
    if (!stepped.HasValue())
        return stepped;
    return Close(context, Ui::CastleSiegeListPanel,
                 Zone(states, CastleLayer::Senior, "cerrar", -1, CloseAt(window.x + 25)));
}
} // namespace

bool TheRegistrationShowsAList(const CastleSiegeState& castle)
{
    const SiegeRegistrationWindow& window = castle.registration;
    return window.tab == ListTab && (ShowsTheSiegeGuilds(window) || ShowsTheRegisteredGuilds(window));
}

Core::Expected<void, std::string> StepTheCastleWindow(const Ui::GameUiContext& context, const CastleStates& states,
                                                      Ui::PanelId id, PanelDialogAnswerer answer)
{
    if (id == Ui::CastleSiegePanel)
        return StepRegistration(context, states);
    if (id == Ui::SecondCastleSiegePanel)
        return StepHunt(context, states, answer);
    return StepSenior(context, states, answer);
}
} // namespace Client::CastleSiege
