#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "GameApi.h"
#include "Protocol/Outgoing.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Ui/OldWindows.h"
#include "Render/ReferenceScreen.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace Client::Tables
{
class TextTable;
}

namespace Client::Crt
{
class CrtRandom;
}

namespace Client::Kernel
{
class WorldState;
} // namespace Client::Kernel

namespace Client::Chat
{
struct ChatReceiveContext;
struct ChatRuntime;
} // namespace Client::Chat

namespace Client::Ui
{
class IGameUiRequests;
} // namespace Client::Ui

// The game's friends (CL9 milestone 9; 04 § Los amigos and 06 § HUD y ventanas, "Los amigos"): opening the window
// from panel 1 (0x491080) and the packets C0..C4 (0x4dc010..0x4dc720) over the old windows' manager and the model at
// [0x5763518].
namespace Client::Messenger
{

// The old windows' Text.bmd texts: the box's (228, 991, 1037 and 1038) and the others by their index.
[[nodiscard]] GAME_API Ui::OldWindowTexts OldWindowTextsOf(const Tables::TextTable* texts);

// Text.bmd's `index` up to its first '\0', as strlen and strcpy read it.
[[nodiscard]] Core::Expected<std::string, std::string> MessengerText(const Tables::TextTable* texts, std::size_t index);

// 0x555190("", text, 1): the empty name is the string 0x6e57a4 in 0x491080 and the .bss ones 0x5767a94 and 0x5767a98
// in 0x4dc010 and 0x4dc3d0 (*static*).
[[nodiscard]] Core::Expected<void, std::string> SystemMessage(Kernel::WorldState& world, Chat::ChatRuntime& chat,
                                                              const Render::Text::ITextMeasure* measure,
                                                              Core::PixelSize screen, std::string_view text,
                                                              std::string_view where);

// The packet for what a friends window asks for (Protocol/Messenger/Friends, and Protocol/Messenger/FriendChat and
// Protocol/Messenger/Letters from milestone 10).
[[nodiscard]] GAME_API Protocol::Outgoing FriendPacketOf(const Ui::FriendSend& send);

// The game's OldWindowStepView::send: the packet through the session. The letter (C2 C5) goes out encrypted as C4
// (0x4992fe..0x499416, Q-C1002): before, a rand() for the padding (0x4992fe) and the serial through the protection
// table (0x5767913), like the C3 F1 02 (0x62449a..0x6244f2). The others go out in clear, without rand().
GAME_API void SendAFriendPacket(Ui::IGameUiRequests& requests, Crt::CrtRandom& random, const Ui::FriendSend& send);

// What 0x491080 reads from the game.
struct FriendsOpenContext
{
    Kernel::WorldState& world;
    Chat::ChatRuntime& chat;
    // The CRT's rand(): the own record's close draws it (3848).
    Crt::CrtRandom& random;
    // What the level message is measured with; without a measurer, the message cuts.
    const Render::Text::ITextMeasure* measure = nullptr;
    Core::PixelSize screen = Render::ReferenceScreen;
    const Tables::TextTable* texts = nullptr;
};

// 0x491080(0x186, 0x106): 0x490830, the level (+0xe) with the own record open (3848 rand() on closing it); below 6,
// text 1067 (0x555190 with type 1, if it is not among the last ones: 0x45db70 with 1); otherwise,
// Messenger::OpenTheFriendsWindow and, if it built it and both banner queues are idle (0x46b7d0), text 1244 to the
// banner.
[[nodiscard]] GAME_API Core::Expected<void, std::string> OpenTheFriends(const FriendsOpenContext& context,
                                                                        const Ui::OldWindowGlobals& globals,
                                                                        const Ui::OldWindowStepView& view);
} // namespace Client::Messenger
