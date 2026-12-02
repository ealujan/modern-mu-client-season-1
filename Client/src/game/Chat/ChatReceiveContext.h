#pragma once

#include "Chat/IChatRoomLinks.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Kernel/SceneId.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace Client::Tables
{
class TextTable;
} // namespace Client::Tables

namespace Client::Crt
{
class CrtRandom;
} // namespace Client::Crt

namespace Client::Kernel
{
class WorldState;
struct WorldEntryResources;
struct WorldRuntime;
} // namespace Client::Kernel

namespace Client::Chat
{
struct ChatReceiveContext
{
    Kernel::WorldState& world;
    // The CRT's rand(): drawn by the closes of the own record in 0x554d20 and in 0x4dd570.
    Crt::CrtRandom& random;
    // What the messages are measured with; without a measurer, the ones that go to the chat stop with an error.
    const Render::Text::ITextMeasure* measure = nullptr;
    Core::PixelSize screen{640, 480};
    // 0x6d5dc8
    std::optional<Kernel::SceneId> scene{};
    // Text.bmd: the 482 of the 0C and the 483 of the 0D with 2.
    const Tables::TextTable* texts = nullptr;
    // 0x6d5edc: the selected one's slot in the selection, from 0 to 4. Empty, the −1.
    std::optional<std::uint8_t> chosenSlot{};
    // 0x4e3450, the Guild Master's 01 (Guild::In::TalkToTheGuildMaster), which the guild lends. Without it, that 01
    // stops.
    Core::Expected<void, std::string> (*talkToTheGuildMaster)(const ChatReceiveContext& context) = nullptr;
    // 0x4c665f, the 0D with 2 to the guild window's notice (Guild::In::AddTheNoticeToTheGuildWindow), which the guild
    // lends. Without it, that 0D stops after its notice.
    Core::Expected<void, std::string> (*addTheGuildNotice)(Kernel::WorldRuntime& runtime,
                                                           const Render::Text::ITextMeasure& measure,
                                                           Core::PixelSize screen, std::string_view text) = nullptr;
    // 0x4c6098: at the login scene the 00 asks the ConnectServer for the list again through the open socket.
    std::function<void()> requestServerList{};
    // The connections of the rooms of the chat with a friend (the session); without them, the CA that enters one stops.
    Chat::IChatRoomLinks* rooms = nullptr;
    // CL9 milestone 10: the game parts the letters' portrait character uses (Messenger/LetterPortrait), which outlive
    // the packet. nullptr: the C7 stops at 0x4dcd0e (P-C212).
    const Kernel::WorldEntryResources* worldEntry = nullptr;
};
} // namespace Client::Chat
