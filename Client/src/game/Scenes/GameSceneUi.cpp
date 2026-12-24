#include "Input/Key.h"

#include "Chat/ChatRuntime.h"
#include "Chat/GameChat.h"
#include "Core/Expected.h"
#include "Gui/WorldOptions.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Hud/GameCommandsWindow.h"
#include "Hud/GameUi.h"
#include "Hud/ModuleStates.h"
#include "Input/MouseMessageState.h"
#include "Input/TextInputEvent.h"
#include "Items/InventoryMoves.h"
#include "Items/Out/ItemRequests.h"
#include "Kernel/MouseState.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Session/RuntimeStates.h"
#include "Kernel/WorldState.h"
#include "Ui/Dialogs.h"
#include "Npc/NpcWindows.h"
#include "Protocol/FrontEnd/CharacterList.h"
#include "Protocol/Items/FloorItems.h"
#include "Protocol/Items/Inventory.h"
#include "Protocol/Outgoing.h"
#include "Scenes/GameScene.h"
#include "Scenes/GameStages.h"
#include "Scenes/SceneUiRequests.h"
#include "Session/SessionContexts.h"
#include "Sound/SoundIds.h"
#include "Social/SocialRequests.h"
#include "Tables/TablesState.h"
#include "Ui/UiCanvas.h"
#include "Ui/GameCursor.h"
#include "Ui/GameKeys.h"
#include "Ui/GameUiState.h"
#include "Ui/Widget.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Scenes
{
namespace
{
// The WndProc: WM_RBUTTONDOWN clears 0x7d36840 and sets 0x7d36880 (with 0x7d3685c at 0, as the press always sees it:
// the previous WM_RBUTTONUP cleared it) and 0x7d3685c; WM_RBUTTONUP clears both and, if 0x7d3685c was set, sets
// 0x7d36840. 0x7d36849 is the left double click and is published separately.
void LatchTheRightButton(Ui::GameUiState& ui, const Input::InputState& input)
{
    const bool down = input.IsDown(Input::MouseButton::Right);
    const bool pressed = input.WasPressed(Input::MouseButton::Right);
    if (pressed)
        ui.rightReleased = false;
    if (!down && (ui.rightDown || pressed))
        ui.rightReleased = true;
    ui.rightClick = down && (ui.rightClick || pressed);
    ui.rightDown = down && (ui.rightDown || pressed);
}

// WM_MOUSEWHEEL (0x4b4c19) writes the wheel of the last message; without messages, the previous one stays.
void LatchTheWheel(Ui::GameUiState& ui, const Input::InputState& input)
{
    if (const float notches = input.LastWheel(); notches != 0.0f)
        ui.wheel = static_cast<std::int32_t>(notches);
}

void OpenTheOptionsPanel(GameFrame& frame, Kernel::WorldState& world)
{
    Chat::ChatRuntime& chat = world.States().chat;
    if (frame.optionsTarget == nullptr)
        frame.optionsTarget = std::make_unique<GameGui::WorldOptionsTarget>(world, chat, frame.context.settings);
    frame.options.Open(GameGui::GameOptionsView(GameGui::OptionsSettingsOf(world, chat), world.GameUi().barDragons),
                       *frame.optionsTarget, frame.screen);
}

// A press and its release inside one frame is still the Enter the chat gets (Q-C630, as PrintScreenEdge).
bool EnterEdge(Ui::GameUiState& ui, const Input::InputState& input)
{
    return Ui::LatchTheKey(ui.keyLatches[Ui::EnterKey.virtualKey],
                           input.IsDown(Input::Key::Enter) || input.WasPressed(Input::Key::Enter));
}

// Esc, the question's Enter or the panel's own step, on the open panel.
void AnswerTheOptionsPanel(GameFrame& frame, Kernel::WorldState& world)
{
    Ui::GameUiState& ui = world.GameUi();
    if (Ui::KeyEdge(ui, *frame.input, Ui::EscapeKey))
    {
        if (frame.options.Escape())
            world.RequestSound(Sound::ButtonClickSound);
    }
    else if (frame.options.IsAsking() && EnterEdge(ui, *frame.input))
    {
        frame.enterTaken = frame.options.Enter();
        if (frame.enterTaken)
            world.RequestSound(Sound::ButtonClickSound);
    }
    else if (frame.options.Step(frame.screen, world.Time().Length())) // 0x623e70
        Hud::Dialogs::PressTheDialogButton(world);
}
} // namespace

// The Esc menu's Opciones asked for it in the last step. Esc closes it as it closed dialog 0x93 (0x623f6a), with the
// sound and before the dialogs read Esc, and so do its accept() and cancel(), with what the close row left (0x6258e7);
// an open list of it goes first, and the next Esc closes it. Esc reaches it before the guards that kept it from dialog
// 0x93 (the friends window, the camera tour, the item lock 0x78abb39): it is drawn over the old windows and the
// dialogs, so the Esc closes it first and the next one reaches them as before, and its close moves no item and sends
// nothing. The question after a new screen takes Esc (back) and Enter (keep) the same way, before the chat reads Enter.
// While either is open, the game reads it as dialog 0x93 (Ui::DialogOpen): the world, the old windows and their keys
// wait, and the cursor is the plain one.
Core::Expected<void, std::string> StepTheOptionsPanel(GameFrame& frame)
{
    frame.enterTaken = false;
    if (frame.context.world == nullptr)
        return {};
    Kernel::WorldState& world = *frame.context.world;
    Ui::GameUiState& ui = world.GameUi();
    if (std::exchange(ui.optionsRequested, false))
        OpenTheOptionsPanel(frame, world);
    if (frame.options.IsOpen())
        AnswerTheOptionsPanel(frame, world);
    world.Dialogs().optionsPanel = frame.options.IsOpen();
    return {};
}

namespace
{
// The text events the chat reads in this step: all of them, but an Enter the options' question took.
std::span<const Input::TextInputEvent> TypedForTheChat(GameFrame& frame,
                                                       std::vector<Input::TextInputEvent>& withoutEnter)
{
    const std::span<const Input::TextInputEvent> typed = frame.input->TextInputEvents();
    if (!std::exchange(frame.enterTaken, false))
        return typed;
    std::ranges::copy_if(typed, std::back_inserter(withoutEnter), [](const Input::TextInputEvent& event)
                         { return event.kind != Input::TextInputEvent::Kind::Key || event.key != Input::Key::Enter; });
    return withoutEnter;
}
} // namespace

Core::Expected<void, std::string> StepTheDialogs(GameFrame& frame)
{
    const Input::InputState& input = *frame.input;
    // Enter does not let the scene in without both.
    if (frame.context.world == nullptr || frame.context.cloth == nullptr)
        return {};
    // The mouse messages the WndProc handled before this turn of the WinMain loop.
    // The dialogs are at the screen's middle: the Hud canvas's mouse (ADR 0031).
    const Ui::Point mouse =
        Ui::MouseInReferenceUnits(input, Render::ScreenLayout::For(frame.screen), Render::Canvas::Hud);
    const Input::MouseMessageState& mouseMessages = input.MouseMessages();
    Kernel::LatchTheLeftRelease(frame.context.world->Mouse(), mouseMessages.leftPress, mouseMessages.leftRelease,
                                mouseMessages.leftDown, mouse.x, mouse.y);
    Kernel::LatchTheLeftButton(frame.context.world->Mouse(), mouseMessages.leftPress, mouseMessages.leftDown);
    if (const std::optional<bool> doubleClick = input.TakeDoubleClickMessage(); doubleClick.has_value())
        frame.context.world->GameUi().doubleClick = *doubleClick;
    LatchTheRightButton(frame.context.world->GameUi(), input);
    LatchTheWheel(frame.context.world->GameUi(), input);
    // The text, editing and composition events, in the order InputState handled them.
    std::vector<Input::TextInputEvent> typedWithoutEnter;
    if (auto typed = Chat::TypeTheGameInput(ChatContext(frame), TypedForTheChat(frame, typedWithoutEnter));
        !typed.HasValue())
        return typed;
    // 0x637c4a..0x637c5c: with 0x5762eb4 at 0 (nobody grabbed the mouse: the chat record or an old window) and scene 5,
    // 0x623e70 before the scene's logic (0x636290), with the world loaded or not.
    if (frame.context.world->GameUi().capture != 0)
        return {};
    SceneUiRequests requests(frame.session, frame.context.log, frame.context.dataRoot);
    std::optional<std::uint8_t> chosenSlot;
    if (frame.session != nullptr)
    {
        if (const Protocol::FrontEnd::CharacterEntry* chosen = frame.session->ChosenCharacter(); chosen != nullptr)
            chosenSlot = chosen->slot;
    }
    const Items::InventoryServices inventory = InventoryContext(frame);
    const Ui::GameUiContext context{.world = *frame.context.world,
                                    .random = frame.context.cloth->random,
                                    .input = input,
                                    .mouseX = mouse.x,
                                    .mouseY = mouse.y,
                                    .measure = frame.context.textMeasure,
                                    .screen = frame.screen,
                                    .texts = frame.texts,
                                    .chosenSlot = chosenSlot,
                                    .requests = &requests,
                                    .inventory = &inventory,
                                    .worldEntry = frame.context.worldEntry,
                                    .sendNpcWindow = NpcWindowSenderOf(frame.session),
                                    .terrain = &MapTerrain(frame)};
    return Hud::StepTheGameDialogs(Ui::OnCanvas(context, Render::Canvas::Hud),
                                   Session::HudModuleStatesOf(*frame.context.world));
}

Core::Expected<void, std::string> StepTheUi(GameFrame& frame)
{
    const Input::InputState& input = *frame.input;
    const Ui::Point mouse = Ui::MouseInReferenceUnits(input, frame.screen);
    SceneUiRequests requests(frame.session, frame.context.log, frame.context.dataRoot);
    const Chat::GameChatContext chat = ChatContext(frame);
    const Items::InventoryServices inventory = InventoryContext(frame);
    // timeGetTime() of the banner's seconds (0x46ada0): the scene clock in ms.
    const std::uint32_t systemTime = SystemTimeOf(frame);
    Hud::ModuleStates states = Session::HudModuleStatesOf(*frame.context.world);
    states.bar = BarPortsOf(frame);
    return Hud::StepTheGameUi(Ui::GameUiContext{.world = *frame.context.world,
                                                .random = frame.context.cloth->random,
                                                .input = input,
                                                .mouseX = mouse.x,
                                                .mouseY = mouse.y,
                                                .measure = frame.context.textMeasure,
                                                .screen = frame.screen,
                                                .chat = &chat,
                                                .texts = frame.texts,
                                                .requests = &requests,
                                                .systemTime = systemTime,
                                                .inventory = &inventory,
                                                .itemSetTables = frame.chatTables.itemSetTables,
                                                .skills = frame.skills,
                                                .worldEntry = frame.context.worldEntry,
                                                .sendNpcWindow = NpcWindowSenderOf(frame.session),
                                                .terrain = &MapTerrain(frame)},
                              states);
}

Npc::NpcWindowSender NpcWindowSenderOf(Session::ServerSession* session)
{
    if (session == nullptr)
        return {};
    return [session](Protocol::Outgoing packet) { return session->WorldSender().Send(std::move(packet)); };
}

Chat::GameChatContext ChatContext(GameFrame& frame)
{
    Session::ServerSession* session = frame.session;
    return Chat::GameChatContext{
        .world = *frame.context.world,
        .chat = frame.context.world->States().chat,
        .random = frame.context.cloth->random,
        .texts = frame.texts,
        .items = frame.items,
        .setOptions = frame.chatTables.setOptions,
        .filter = frame.chatTables.filter,
        .filterName = frame.chatTables.filterName,
        .addedEmotes = frame.context.world->States().tables.addedEmotes,
        .measure = frame.context.textMeasure,
        .screen = frame.screen,
        .send = session != nullptr
                    ? Chat::ChatSender([session](Protocol::Outgoing packet)
                                       { static_cast<void>(session->WorldSender().Send(std::move(packet))); })
                    : Chat::ChatSender{},
        .clipboard = frame.context.clipboard,
        .models = frame.models,
        .faunaModels = &LoadedFaunaModels(frame),
        .requestAGuildJoin = [&guild = frame.context.world->States().guild](const Chat::GameChatContext& chat)
        { return Hud::RequestAGuildJoin(chat, guild); },
        .requestAGuildRelation = Hud::RequestAGuildRelation,
        .requestATrade = Social::RequestATradeFromTheChat,
        .requestAParty = Social::RequestAPartyFromTheChat,
        .requestADuel = Social::RequestADuelFromTheChat,
        .requestShopItems = Social::RequestTheShopItemsFromTheChat};
}

Items::InventoryServices InventoryContext(GameFrame& frame)
{
    Items::InventoryServices services = frame.context.worldEntry != nullptr
                                            ? Items::InventoryServicesOf(*frame.context.worldEntry)
                                            : Items::InventoryServices{};
    if (frame.context.worldEntry == nullptr)
    {
        services.items = frame.items;
        services.texts = frame.texts;
    }
    if (Session::ServerSession* session = frame.session; session != nullptr)
    {
        services.sendItemMove = [session](const Protocol::Items::ItemMove& move)
        { return Items::Out::SendItemMove(session->WorldSender(), move); };
        // The 23, the 22 and the 26.
        services.sendDrop = [session](const Protocol::Items::Drop& drop)
        { return Items::Out::SendDrop(session->WorldSender(), drop); };
        services.sendPickUp = [session](std::uint16_t index)
        { return Items::Out::SendPickUp(session->WorldSender(), index); };
        services.sendUseItem = [session](const Protocol::Items::UseItem& use)
        { return Items::Out::SendUseItem(session->WorldSender(), use); };
        // The trade's 3C, sent by picking up and dropping in its grid.
        services.sendGamePacket = [session](Protocol::Outgoing packet)
        { static_cast<void>(session->WorldSender().Send(std::move(packet))); };
    }
    services.pickTheGround = [&frame] { return GroundUnderTheMouse(frame); };
    return services;
}

} // namespace Client::Scenes
