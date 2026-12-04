#include "Ui/Notices.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Client::Ui
{
namespace
{
NoticeTexts One(std::size_t text)
{
    return NoticeTexts{.first = text, .second = std::nullopt};
}

NoticeId Notice(NoticeId notice)
{
    return notice;
}

struct NoticeText
{
    NoticeId notice = 0;
    std::size_t text = 0;
};

// The notices of a single text.
constexpr std::array OneTexts{NoticeText{0x15, 407},
                              NoticeText{0x16, 414},
                              NoticeText{0x17, 415},
                              NoticeText{0x18, 416},
                              NoticeText{ServerFullNotice, 416},
                              NoticeText{0x19, 417},
                              NoticeText{BlockedAccountNotice, 417},
                              NoticeText{0x1b, 408},
                              NoticeText{0x1c, 409},
                              NoticeText{0x25, 433},
                              NoticeText{0x26, 435},
                              NoticeText{EmptyAccountNotice, 403},
                              NoticeText{EmptyPasswordNotice, 404},
                              NoticeText{ConnectFailedNotice, 402},
                              NoticeText{LockedCharacterNotice, 434},
                              NoticeText{CreateRefusedNotice, 1716},
                              NoticeText{CharacterLimitNotice, 396},
                              NoticeText{PleaseWaitNotice, 471},
                              NoticeText{ConfirmDeletionNotice, 1712},
                              NoticeText{DeletionCodeNotice, 1713},
                              NoticeText{CharacterDeletedNotice, 1714},
                              NoticeText{BlockedCharacterNotice, 439},
                              NoticeText{ForbiddenNameNotice, 1715},
                              NoticeText{ShortNameNotice, 390},
                              NoticeText{SymbolNameNotice, 391},
                              NoticeText{HighLevelNotice, 1711},
                              NoticeText{InvalidCodeNotice, 401},
                              NoticeText{GuildMemberNotice, 1654}};
} // namespace

std::optional<NoticeTexts> TextsOf(NoticeId notice)
{
    // 0x6431b0's jump table, with the texts at 0x76bd1dc + 300 · index.
    if (notice == 0x1a || notice == VersionMismatchNotice)
        return NoticeTexts{.first = 405, .second = 406};
    if (notice >= 0x1d && notice <= 0x20)
        return One(410 + static_cast<std::size_t>(notice - 0x1d));
    if (notice >= 0x22 && notice <= 0x24)
        return One(597 + static_cast<std::size_t>(notice - 0x22));
    for (const auto& [id, text] : OneTexts)
    {
        if (id == notice)
            return One(text);
    }
    return std::nullopt;
}

NoticeKind KindOf(NoticeId notice)
{
    switch (notice)
    {
    case PleaseWaitNotice:
        return NoticeKind::NoButton;
    case ConfirmDeletionNotice:
        return NoticeKind::OkCancel;
    case DeletionCodeNotice:
        return NoticeKind::Code;
    default:
        return NoticeKind::Ok;
    }
}

std::optional<NoticeId> NoticeOfCreateResult(std::uint8_t result)
{
    switch (result)
    {
    case 0:
        return Notice(CreateRefusedNotice);
    case 2:
        return Notice(CharacterLimitNotice);
    default:
        return std::nullopt;
    }
}

NoticeId NoticeOfDeleteResult(std::uint8_t result)
{
    switch (result)
    {
    case 0:
        return GuildMemberNotice;
    case 1:
        return CharacterDeletedNotice;
    case 3:
        return BlockedCharacterNotice;
    default:
        return InvalidCodeNotice;
    }
}

std::optional<NoticeId> NoticeOfLoginResult(std::uint8_t result)
{
    // 0x4e5ebc and 0x4e5f04; what is not in the tables goes to 0x4e2d66's default, the 0x1b.
    switch (result)
    {
    case 0:
        return Notice(0x15);
    case 1:
        return std::nullopt;
    case 2:
        return Notice(0x16);
    case 3:
        return Notice(0x17);
    case 4:
        return Notice(0x18);
    case 5:
        return Notice(0x19);
    case 6:
        return Notice(0x1a);
    case 8:
        return Notice(0x1c);
    case 9:
        return Notice(0x25);
    case 10:
        return Notice(0x1d);
    case 11:
        return Notice(0x1e);
    case 12:
        return Notice(0x1f);
    case 13:
        return Notice(0x20);
    case 17:
        return Notice(0x26);
    case 192:
    case 208:
        return Notice(0x22);
    case 193:
    case 209:
        return Notice(0x23);
    case 194:
    case 210:
        return Notice(0x24);
    default:
        return Notice(0x1b);
    }
}

NoticeFollowUp FollowUpOf(NoticeId notice)
{
    switch (notice)
    {
    case 0x15:
    case EmptyPasswordNotice:
        return NoticeFollowUp::ReopenAtPassword;
    case 0x16:
    case 0x17:
    case 0x18:
    case 0x19:
    case 0x1b:
    case 0x1d:
    case 0x1e:
    case 0x1f:
    case 0x20:
    case 0x22:
    case 0x23:
    case 0x24:
    case 0x25:
    case 0x26:
    case EmptyAccountNotice:
        return NoticeFollowUp::ReopenAtAccount;
    case 0x1a:
    case 0x1c:
    case VersionMismatchNotice:
    case ConnectFailedNotice:
        return NoticeFollowUp::Quit;
    case ConfirmDeletionNotice:
        return NoticeFollowUp::AskForTheCode;
    case DeletionCodeNotice:
        return NoticeFollowUp::SendTheDeletion;
    default:
        return NoticeFollowUp::Close;
    }
}
} // namespace Client::Ui
