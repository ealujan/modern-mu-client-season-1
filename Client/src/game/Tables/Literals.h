#pragma once

#include "GameApi.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

// The Korean texts that main.exe c32bbd5f holds in its own .data, not in Text.bmd. Each has the msgctxt
// "literal:<name>" in the catalogs, with the Korean read right as msgid; mutools keeps the same list
// (core/game_texts.py).
namespace Client::Tables
{
class TextTable;

enum class Literal : std::uint8_t
{
    // 0x6c9350..0x6c9737: the event ticket's ten prizes, in the order of its durability.
    TicketPrizeHiddinkTrip,
    TicketPrizeComputer,
    TicketPrizeCamera,
    TicketPrizeMouseAndKeyboard,
    TicketPrizeMemory,
    TicketPrizeMagazine,
    TicketPrizeGiftCard,
    TicketPrizeMug,
    TicketPrizeShirt,
    TicketPrizeFreeHours,
    // 0x6d69a8: a panel dialog asked for with another one open.
    PanelDialogBusy,
    // 0x6d6320: the server change's error.
    ServerMoveError,
    // 0x6c8618 and 0x6c862c: the castle weapon's two failures.
    SiegeWeaponSelectFailed,
    SiegeWeaponFireFailed,
};

inline constexpr std::size_t LiteralCount = 14;

struct LiteralWords
{
    std::string_view name;
    // The binary's bytes (EUC-KR), without their '\0'.
    std::string_view bytes;
    std::string_view korean;
};

inline constexpr std::array<LiteralWords, LiteralCount> Literals{{
    {"ticket-prize-hiddink-trip", "\xc8\xf7\xb5\xf9\xc5\xa9 \xb0\xed\xc7\xe2 \xbf\xa9\xc7\xe0\xb1\xc7",
     "히딩크 고향 여행권"},
    {"ticket-prize-computer",
     "\xc6\xe6\xc6\xbc\xbe\xf6"
     "4 \xc4\xc4\xc7\xbb\xc5\xcd",
     "펜티엄4 컴퓨터"},
    {"ticket-prize-camera", "\xb5\xf0\xc1\xf6\xc5\xbb\xc4\xab\xb8\xde\xb6\xf3", "디지탈카메라"},
    {"ticket-prize-mouse-and-keyboard",
     "\xb7\xce\xc1\xf6\xc5\xd8 \xb9\xab\xbc\xb1 \xb8\xb6\xbf\xec\xbd\xba+\xc5\xb0\xba\xb8\xb5\xe5 \xbc\xbc\xc6\xae",
     "로지텍 무선 마우스+키보드 세트"},
    {"ticket-prize-memory", "256M \xb7\xa5", "256M 램"},
    {"ticket-prize-magazine", "6\xb0\xb3\xbf\xf9 \xc0\xe2\xc1\xf6 \xb1\xb8\xb5\xb6\xb1\xc7", "6개월 잡지 구독권"},
    {"ticket-prize-gift-card", "\xb9\xae\xc8\xad\xbb\xf3\xc7\xb0\xb1\xc7(\xb8\xb8\xbf\xf8)", "문화상품권(만원)"},
    {"ticket-prize-mug", "\xb9\xc2 \xb8\xd3\xb1\xd7\xc4\xc5", "뮤 머그컵"},
    {"ticket-prize-shirt", "\xb9\xc2 T\xbc\xc5\xc3\xf7", "뮤 T셔츠"},
    {"ticket-prize-free-hours", "\xb9\xc2 10\xbd\xc3\xb0\xa3 \xb9\xab\xb7\xe1\xc0\xcc\xbf\xeb\xb1\xc7",
     "뮤 10시간 무료이용권"},
    {"dialog-already-open",
     "\xc0\xcc\xb9\xcc \xc6\xcb\xbe\xf7\xc3\xa2\xc0\xcc \xb6\xb0 \xc0\xd6\xbd\xc0\xb4\xcf\xb4\xd9.",
     "이미 팝업창이 떠 있습니다."},
    {"server-move-error",
     "\xbc\xad\xb9\xf6 \xc0\xcc\xc0\xfc\xbd\xc3 \xbf\xc0\xb7\xf9 \xb9\xdf\xbb\xfd : "
     "\xb9\xae\xc0\xc7 \xb9\xd9\xb6\xf7",
     "서버 이전시 오류 발생 : 문의 바람"},
    {"siege-weapon-select-failed", "\xb0\xf8\xbc\xba \xb9\xab\xb1\xe2 \xbc\xb1\xc5\xc3 \xbd\xc7\xc6\xd0",
     "공성 무기 선택 실패"},
    {"siege-weapon-fire-failed",
     "\xb0\xf8\xbc\xba\xb9\xab\xb1\xe2 \xb9\xdf\xbb\xe7 \xbd\xc7\xc6\xd0\xc7\xdf\xbd\xc0\xb4\xcf\xb4\xd9.",
     "공성무기 발사 실패했습니다."},
}};

[[nodiscard]] constexpr const LiteralWords& LiteralOf(Literal literal)
{
    return Literals[static_cast<std::size_t>(literal)];
}

// The catalog's words. Without one (or without a table), the binary's bytes read as windows-1252, as the client
// showed them before it had languages.
[[nodiscard]] GAME_API std::string Shown(const TextTable* texts, Literal literal);
} // namespace Client::Tables
