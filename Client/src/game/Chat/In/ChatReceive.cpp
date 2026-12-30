#include "Chat/In/ChatReceive.h"

#include "Network/WireText.h"
#include "Tables/ItemCode.h"
#include "Actors/ActorName.h"
#include "Kernel/ActorSearch.h"
#include "Core/Expected.h"
#include "Protocol/Chat/Messages.h"
#include "Protocol/Player/OptionData.h"
#include "Models/LogicalAccess.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/PackedColor.h"
#include "Kernel/ActorState.h"
#include "Chat/ChatBubbles.h"
#include "Chat/GameMessages.h"
#include "Kernel/OwnCharacterRecord.h"
#include "Kernel/SceneId.h"
#include "Kernel/WorldState.h"
#include "Ui/GameText.h"
#include "Ui/MessageArea.h"
#include "Ui/SlideBanner.h"
#include "Chat/WhisperSenders.h"
#include "Sound/SoundIds.h"
#include "Audio/SoundId.h"
#include "Tables/SkillId.h"
#include "Chat/ChatRuntime.h"
#include "Kernel/QuickSlots.h"
#include "Ui/GameUiState.h"
#include "Chat/ChatReceiveContext.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Client::Chat::In
{
namespace
{
using Tables::FirstCodeOf;
using Tables::ItemGroup;

// 0x4c62ed..0x4c6326: the marks of pkt[0xd].
constexpr char PartyMark = '~';
constexpr char GuildMark = '@';
constexpr char BubbleMark = '#';
// 0x4c62f6, 0x4c6334, 0x4c6352 and 0x4c6386: 0xe DWORDs and 3 bytes (59), 0xe DWORDs and 2 (58), or 0xf DWORDs (60).
constexpr std::size_t MarkedTextBytes = 59;
constexpr std::size_t GuildNoticeTextBytes = 58;
// Text.bmd: the whisper's error (0x76e06b4) and the guild notice's format (0x76e07e0).
constexpr std::size_t WhisperFailedText = 482;
constexpr std::size_t GuildNoticeText = 483;
// 0x4e3550: the whisper sound with 0x77f3b78.
constexpr Audio::SoundId WhisperSound = Sound::WhisperSound;
// 0x4e341d: the hero at +0x368 with 0x80; 0x6c8404: "길드 마스터" in EUC-KR, the 12 bytes REPE CMPSB compares.
constexpr std::uint8_t GuildMasterStatus = 0x80;
constexpr std::array<std::uint8_t, 12> GuildMasterName{0xb1, 0xe6, 0xb5, 0xe5, 0x20, 0xb8,
                                                       0xb6, 0xbd, 0xba, 0xc5, 0xcd, 0x00};
// 0x4c65b0: the 0D's types.
constexpr std::uint8_t CenterNotice = 0;
constexpr std::uint8_t SystemNotice = 1;
constexpr std::uint8_t GuildNotice = 2;
constexpr std::uint8_t FirstSlideNotice = 10;
constexpr std::uint8_t LastSlideNotice = 15;
// 0x6b8a34: 0.1f, the banner's speed per unit of pkt[0xc].
constexpr float SlideSpeedStep = 0.1f;
// 0x4dd7c3..0x4dd88d: the flags and the fields of the F3 30.
constexpr std::uint8_t AutoAttackFlag = 0x01;
constexpr std::uint8_t NoticeSoundFlag = 0x04;
constexpr std::uint8_t SlidesOffFlag = 0x10;
constexpr Tables::ItemCode QuickSlotBase = FirstCodeOf(ItemGroup::Potions);
constexpr std::uint8_t RowsPerStep = 3;
constexpr std::uint8_t NibbleShift = 4;
constexpr std::uint8_t LowNibble = 0x0f;
// 0x6b87b8: 0.1f.
constexpr float AlphaStep = 0.1f;
using Tables::NoSkill;

// Up to the first '\0', as strlen and strcpy read it.
std::string_view CString(std::string_view text)
{
    const std::size_t end = text.find('\0');
    return end == std::string_view::npos ? text : text.substr(0, end);
}

// The name of pkt[3..12] in the zeroed 11-byte buffer.
std::string SpeakerName(const Protocol::Chat::SpokenText& spoken)
{
    std::string name;
    for (const std::byte value : spoken.name)
    {
        if (value == std::byte{0})
            break;
        name.push_back(std::to_integer<char>(value));
    }
    return name;
} // namespace Client::Chat::In

// The wire's bytes, after every cut, to the letters the client keeps.
std::string Shown(std::string_view bytes, const ChatReceiveContext& context)
{
    return Network::WireText(std::string(bytes)).Shown(context.world.Encodings().server);
}

// `count` bytes from pkt[0xd + skip] in the zeroed 61-byte buffer: what did not arrive is '\0'.
std::string_view CopiedText(std::string_view raw, std::size_t skip, std::size_t count)
{
    if (skip >= raw.size())
        return {};
    return CString(raw.substr(skip, count));
}

Core::Expected<const Render::Text::ITextMeasure*, std::string> MeasureOf(const ChatReceiveContext& context,
                                                                         std::string_view what)
{
    if (context.measure == nullptr)
        return Core::Unexpected(std::string(what) + ": no hay con qué medir el mensaje");
    return context.measure;
}

Core::Expected<void, std::string> AddMessage(const ChatReceiveContext& context, std::string_view name,
                                             std::string_view text, std::int32_t type)
{
    auto measure = MeasureOf(context, "0x555190");
    if (!measure.HasValue())
        return Core::Unexpected(measure.Error());
    return AddGameMessage(context.world, context.chat, *measure.Value(), context.screen, name, text, type);
}

Core::Expected<std::string_view, std::string> TextOf(const ChatReceiveContext& context, std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(context.texts, index);
    if (!text)
        return Core::Unexpected("el texto " + std::to_string(index) + " de Text.bmd no está");
    return CString(*text);
}

// REPE CMPSB of 12 bytes from +0x1d9: the name's ten, +0x1e3 and +0x1e4, which MuRet does not have and takes as 0.
bool IsTheGuildMaster(const Kernel::ActorState& actor)
{
    for (std::size_t i = 0; i < actor.name.size(); ++i)
    {
        if (std::to_integer<std::uint8_t>(actor.name[i]) != GuildMasterName[i])
            return false;
    }
    return actor.byte1e3 == GuildMasterName[actor.name.size()];
}

} // namespace

Core::Expected<void, std::string> ApplyChat(const Protocol::Chat::Chat& chat, const ChatReceiveContext& context)
{
    if (context.scene == Kernel::SceneId::Login)
    {
        if (context.requestServerList)
            context.requestServerList();
        return {};
    }
    auto measure = MeasureOf(context, "0x4c6070");
    if (!measure.HasValue())
        return Core::Unexpected(measure.Error());
    const std::string name = SpeakerName(chat);
    const std::string_view raw = chat.text.Bytes();
    const char mark = raw.empty() ? '\0' : raw.front();
    const ChatBubbleMeasure bubbleMeasure{
        .measure = *measure.Value(), .screen = context.screen, .texts = context.texts};
    if (mark == PartyMark)
        return AddMessage(context, name, Shown(CopiedText(raw, 1, MarkedTextBytes), context), Ui::PartyMessage);
    if (mark == GuildMark)
    {
        if (raw.size() > 1 && raw[1] == GuildMark)
            return AddMessage(context, name, Shown(CopiedText(raw, 2, GuildNoticeTextBytes), context),
                              Ui::GuildNoticeMessage);
        return AddMessage(context, name, Shown(CopiedText(raw, 1, MarkedTextBytes), context), Ui::GuildMessage);
    }
    if (mark == BubbleMark)
        return AddChatBubbleByName(context.world, context.chat, bubbleMeasure, name,
                                   Shown(CopiedText(raw, 1, MarkedTextBytes), context), ChatBubbleMode::Log);
    const std::string text = Shown(CopiedText(raw, 0, Protocol::Chat::SpokenTextSize), context);
    if (auto bubble = AddChatBubbleByName(context.world, context.chat, bubbleMeasure, name, text, ChatBubbleMode::Chat);
        !bubble.HasValue())
        return bubble;
    return AddMessage(context, name, text, Ui::ChatMessage);
}

Core::Expected<void, std::string> ApplyKeyChat(const Protocol::Chat::KeyChat& chat, const ChatReceiveContext& context)
{
    Kernel::WorldState& world = context.world;
    const std::size_t index = Kernel::ActorWithKey(world, chat.key);
    const auto actors = world.Actors();
    const Kernel::ActorState& speaker = actors[index];
    if (world.Hero().guildStatus == GuildMasterStatus && IsTheGuildMaster(speaker))
    {
        if (context.talkToTheGuildMaster == nullptr)
            return Core::Unexpected(std::string("0x4e3450: el 01 del Guild Master sin el gremio"));
        return context.talkToTheGuildMaster(context);
    }
    auto measure = MeasureOf(context, "0x4e34d6");
    if (!measure.HasValue())
        return Core::Unexpected(measure.Error());
    return AddChatBubble(
        world, context.chat,
        ChatBubbleMeasure{.measure = *measure.Value(), .screen = context.screen, .texts = context.texts},
        Actors::ChatNameOf(speaker), Shown(CString(chat.text.Bytes()), context), index, ChatBubbleMode::Chat);
}

Core::Expected<void, std::string> ApplyWhisper(const Protocol::Chat::Whisper& whisper,
                                               const ChatReceiveContext& context)
{
    if (context.chat.whisperBlocked)
        return {};
    const std::string name = SpeakerName(whisper);
    const std::string text = Shown(CopiedText(whisper.text.Bytes(), 0, Protocol::Chat::SpokenTextSize), context);
    // 0x554d20(10, name): the level (+0xe) is read with the record open, and the list is looked at after closing it.
    std::uint16_t level = 0;
    {
        const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        level = context.world.OwnCharacter().level;
    }
    Chat::RememberTheWhisperSender(context.chat.whisperSenders, level, name);
    // 0x41ed10(0x26, 0, 0).
    if (context.chat.noticeSound)
        context.world.RequestSound(WhisperSound);
    return AddMessage(context, name, text, Ui::WhisperMessage);
}

Core::Expected<void, std::string> ApplyWhisperResult(const Protocol::Chat::WhisperResult& result,
                                                     const ChatReceiveContext& context)
{
    if (result.result != 0)
        return {};
    auto text = TextOf(context, WhisperFailedText);
    if (!text.HasValue())
        return Core::Unexpected(text.Error());
    const std::string target(CString(context.chat.lastWhisperTarget));
    return AddMessage(context, target, text.Value(), Ui::ErrorMessage);
}

Core::Expected<void, std::string> ApplyNotice(const Protocol::Chat::Notice& notice, const ChatReceiveContext& context)
{
    const std::string text = Shown(CString(notice.text.Bytes()), context);
    if (notice.type == CenterNotice)
    {
        auto measure = MeasureOf(context, "0x554610");
        if (!measure.HasValue())
            return Core::Unexpected(measure.Error());
        Ui::AddNotice(context.chat.area, *measure.Value(), context.world.Hud().dcFont, text, 0);
        return {};
    }
    if (notice.type == SystemNotice)
    {
        // 0x4c65d8: outside the selection, 0x555190 with the "" of 0x5767980.
        if (context.scene != Kernel::SceneId::CharacterSelect)
            return AddMessage(context, {}, text, Ui::SystemMessage);
        // 0x4c65f9..0x4c662a: the bar's strip (+0x510), once; then, with the "" of 0x5767984.
        if (context.chat.selectionNoticeTaken)
            return AddMessage(context, {}, text, Ui::SystemMessage);
        context.chat.selectionNoticeTaken = true;
        context.chat.selectionNotice = std::string(text);
        return {};
    }
    if (notice.type == GuildNotice)
    {
        auto format = TextOf(context, GuildNoticeText);
        if (!format.HasValue())
            return Core::Unexpected(format.Error());
        auto measure = MeasureOf(context, "0x554610");
        if (!measure.HasValue())
            return Core::Unexpected(measure.Error());
        // 0x4c6645: sprintf to a 100-byte buffer, without a limit (Q-C514).
        const std::array<std::string_view, 1> arguments{text};
        const std::string line = Ui::PlaceArguments(format.Value(), arguments);
        Ui::AddNotice(context.chat.area, *measure.Value(), context.world.Hud().dcFont, line, 1);
        // 0x4c665f: 0x651680 with the packet's text, to the list of the guild window's notice.
        if (context.addTheGuildNotice == nullptr)
            return Core::Unexpected(std::string("0x4c665f: el aviso del gremio sin su ventana"));
        return context.addTheGuildNotice(*measure.Value(), context.screen, text);
    }
    if (notice.type < FirstSlideNotice || notice.type > LastSlideNotice || text.empty())
        return {};
    // 0x4c667d..0x4c66b3: 0x46b720(pkt[4], pkt[6..7], text, type − 10, pkt[0xc] · 0.1f, pkt[8..0xb]). The x87
    // multiplies the byte by the float and stores as float: the product is exact and is rounded once. 0x46b720 and
    // 0x46abf0 only queue in scene 5.
    if (context.scene != Kernel::SceneId::Game)
        return {};
    const auto speed = static_cast<float>(static_cast<double>(notice.speed) * static_cast<double>(SlideSpeedStep));
    Ui::QueueTheSlide(context.world.Hud().slides, notice.byte4, notice.word6, text, notice.type - FirstSlideNotice,
                      speed, Render::PackedColor{notice.color});
    return {};
}

Core::Expected<void, std::string> ApplyOptionData(const Protocol::Player::OptionData& data,
                                                  const ChatReceiveContext& context)
{
    // 0x4dd632..0x4dd645: +0x26c + [0x6d5edc] · 0x100. With −1 it would be +0x16c..+0x26b, which MuRet does not have.
    if (!context.chosenSlot || *context.chosenSlot >= Kernel::OwnSkillKeyPlaces)
        return Core::Unexpected(std::string("0x4dd645: sin elegido (0x6d5edc), el F3 30 escribe fuera de las teclas "
                                            "de las skills (+0x16c del registro propio)"));
    {
        const Models::LogicalAccess own(context.world.OwnRecordDepth(), context.random, Models::OwnRecordCloseRandoms);
        Kernel::OwnCharacterRecord& record = context.world.OwnCharacter();
        std::array<std::uint8_t, Kernel::OwnSkillKeyBytes>& keys = record.skillKeys[*context.chosenSlot];
        keys.fill(NoSkill);
        for (std::size_t key = 0; key < data.skillKeys.size(); ++key)
        {
            const std::uint8_t skill = data.skillKeys[key];
            if (skill == NoSkill)
                continue;
            for (std::size_t at = 0; at < Kernel::OwnSkillKeyBytes; ++at)
            {
                if (Kernel::OwnSkillByte(record, at) == skill)
                {
                    keys[at] = static_cast<std::uint8_t>(key);
                    break;
                }
            }
        }
    }
    context.world.GameUi().autoAttack = (data.flags & AutoAttackFlag) == AutoAttackFlag;
    context.chat.noticeSound = (data.flags & NoticeSoundFlag) == NoticeSoundFlag;
    context.chat.slidesOn = (data.flags & SlidesOffFlag) != SlidesOffFlag;
    for (std::size_t slot = 0; slot < data.quickSlots.size(); ++slot)
        context.world.Hud().quickSlots.types[slot] = Number(QuickSlotBase) + data.quickSlots[slot];
    // 0x4dd82c..0x4dd839: a byte IMUL: (pkt[0x12] >> 4) · 3, which does not go past 45.
    const auto rows = static_cast<std::uint8_t>((data.chatWindow >> NibbleShift) * RowsPerStep);
    if (rows == 0)
        context.world.GameUi().chatModes.placement = 0;
    else
    {
        context.world.GameUi().chatModes.placement = 1;
        // The log's vtable + 0x3c: 0x472020, +0x104.
        context.chat.log.rows = rows;
    }
    // 0x4dd87e: FILD, FMUL by the float and FSTP: the product is exact and is rounded once.
    context.chat.log.alpha =
        static_cast<float>(static_cast<double>(data.chatWindow & LowNibble) * static_cast<double>(AlphaStep));
    return {};
}
} // namespace Client::Chat::In
