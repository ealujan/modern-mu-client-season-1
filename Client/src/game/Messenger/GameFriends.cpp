#include "Messenger/GameFriends.h"

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Crt/CrtRandom.h"
#include "Network/WireText.h"
#include "Protocol/Messenger/FriendChat.h"
#include "Protocol/Messenger/Friends.h"
#include "Protocol/Messenger/Letters.h"
#include "Protocol/Outgoing.h"
#include "Models/LogicalAccess.h"
#include "Chat/In/ChatReceive.h"
#include "Chat/GameMessages.h"
#include "Ui/OldWindowRuntime.h"
#include "Ui/GameUiContext.h"
#include "Kernel/WorldState.h"
#include "Ui/ChatLog.h"
#include "Ui/FriendWindows.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/OldWindows.h"
#include "Ui/SlideBanner.h"
#include "Ui/KitColors.h"
#include "Chat/ChatRuntime.h"
#include "Render/PackedColor.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Messenger
{
namespace
{
// 0x491080: 0x46b720(1, 0, 1244, 2, 2.5, 0xffc8dce6).
constexpr std::int32_t HelpRepeats = 1;
constexpr std::uint16_t HelpGap = 0;
constexpr std::int32_t HelpKind = 2;
constexpr float HelpSpeed = 2.5f;
constexpr Render::PackedColor HelpColor = Ui::KitColors::Pearl;
// The message box's texts.
constexpr std::size_t NoticeTitle = 228;
constexpr std::size_t QuestionTitle = 991;
constexpr std::size_t YesLabel = 1037;
constexpr std::size_t NoLabel = 1038;

// Up to the first '\0', as strlen and strcpy read it.
std::string CString(std::string_view text)
{
    return std::string(text.substr(0, text.find('\0')));
}

} // namespace

Core::Expected<std::string, std::string> MessengerText(const Tables::TextTable* texts, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(texts, index);
    if (!text)
        return Core::Unexpected("el texto " + std::to_string(index) + " de Text.bmd no está");
    return CString(*text);
}

// 0x555190("", text, 1): the empty name is the string 0x6e57a4 in 0x491080 and the .bss ones 0x5767a94 and 0x5767a98
// in 0x4dc010 and 0x4dc3d0 (*static*).
Core::Expected<void, std::string> SystemMessage(Kernel::WorldState& world, Chat::ChatRuntime& chat,
                                                const Render::Text::ITextMeasure* measure, Core::PixelSize screen,
                                                std::string_view text, std::string_view where)
{
    if (measure == nullptr)
        return Core::Unexpected(std::string(where) + ": no hay con qué medir el mensaje");
    return Chat::AddGameMessage(world, chat, *measure, screen, "", text, Ui::SystemMessage);
}

Ui::OldWindowTexts OldWindowTextsOf(const Tables::TextTable* texts)
{
    const auto at = [texts](std::size_t index)
    {
        const std::optional<std::string_view> text = Ui::TextAt(texts, index);
        return text ? CString(*text) : std::string();
    };
    return Ui::OldWindowTexts{.notice = at(NoticeTitle),
                              .question = at(QuestionTitle),
                              .yes = at(YesLabel),
                              .no = at(NoLabel),
                              .lookup = at,
                              .recordLookup = [texts](std::size_t index)
                              { return CString(Ui::RecordAt(texts, index).value_or(std::string_view{})); }};
}

Protocol::Outgoing FriendPacketOf(const Ui::FriendSend& send)
{
    switch (send.kind)
    {
    case Ui::FriendSendKind::Add:
        return Protocol::Messenger::WriteFriendAdd(Network::WireText(send.name));
    case Ui::FriendSendKind::Answer:
        return Protocol::Messenger::WriteFriendAnswer(send.value, Network::WireText(send.name));
    case Ui::FriendSendKind::Delete:
        return Protocol::Messenger::WriteFriendDelete(Network::WireText(send.name));
    case Ui::FriendSendKind::State:
        return Protocol::Messenger::WriteFriendState(send.value);
    // CL9 hito 10.
    case Ui::FriendSendKind::RoomRequest:
        return Protocol::Messenger::WriteRoomRequest(Network::WireText(send.name));
    case Ui::FriendSendKind::Invite:
        return Protocol::Messenger::WriteInvite(Network::WireText(send.name), send.room,
                                                static_cast<std::uint32_t>(send.window));
    case Ui::FriendSendKind::LetterSend:
        return Protocol::Messenger::WriteLetterSend(
            Protocol::Messenger::LetterToSend{.window = static_cast<std::uint32_t>(send.window),
                                              .name = Network::WireText(send.name),
                                              .subject = Network::WireText(send.subject),
                                              .direction = send.value,
                                              .action = send.action,
                                              .body = Network::WireText(send.body)});
    case Ui::FriendSendKind::LetterRead:
        return Protocol::Messenger::WriteLetterReadRequest(send.index);
    case Ui::FriendSendKind::LetterDelete:
        return Protocol::Messenger::WriteLetterDelete(send.index);
    case Ui::FriendSendKind::LetterList:
        return Protocol::Messenger::WriteLetterListRequest();
    case Ui::FriendSendKind::ListRequest:
    default:
        return Protocol::Messenger::WriteFriendListRequest();
    }
}

void SendAFriendPacket(Ui::IGameUiRequests& requests, Crt::CrtRandom& random, const Ui::FriendSend& send)
{
    if (send.kind == Ui::FriendSendKind::LetterSend)
    {
        static_cast<void>(random.Next());
        std::uint8_t serialDepth = 0;
        {
            const Models::LogicalAccess serial(serialDepth, random, Models::SerialCloseRandoms);
        }
    }
    requests.SendFriendPacket(FriendPacketOf(send));
}

Core::Expected<void, std::string> OpenTheFriends(const FriendsOpenContext& context, const Ui::OldWindowGlobals& globals,
                                                 const Ui::OldWindowStepView& view)
{
    Ui::ForgetTheHiddenWindows(context.world.OldWindows());
    // 0x491096: with 0x6c7b8c at 0, text 992 and nothing else; it is at 1.
    std::uint16_t level = 0;
    {
        const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        level = context.world.OwnCharacter().level;
    }
    if (level < Ui::FriendsLevel)
    {
        auto text = MessengerText(context.texts, Ui::FriendsLevelText);
        if (!text.HasValue())
            return Core::Unexpected(std::move(text).Error());
        if (Ui::SaidRecently(context.chat.log, text.Value(), 1))
            return {};
        return SystemMessage(context.world, context.chat, context.measure, context.screen, text.Value(), "0x4912fd");
    }
    auto opened =
        Ui::OpenTheFriendsWindow(context.world.OldWindows(), Ui::FriendsWindowX, Ui::FriendsWindowY, globals, view);
    if (!opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    if (!opened.Value())
        return {};
    // 0x4914a1: 0x46b7d0, both queues with nothing to pass.
    Ui::SlideBanner& slides = context.world.Hud().slides;
    if (!Ui::SlideQueueIsIdle(slides.bold) || !Ui::SlideQueueIsIdle(slides.normal))
        return {};
    auto help = MessengerText(context.texts, Ui::FriendsHelpText);
    if (!help.HasValue())
        return Core::Unexpected(std::move(help).Error());
    Ui::QueueTheSlide(slides, HelpRepeats, HelpGap, help.Value(), HelpKind, HelpSpeed, HelpColor);
    return {};
}
} // namespace Client::Messenger
