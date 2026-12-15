#pragma once

#include "GameApi.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowDraw.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <variant>
#include <vector>

// The friends window as plain data (interface step 6, social Task 7): its header, its three tabs and what each reads
// of the game at the point where 0x4a2620 draws them. Texts in UTF-8; the rows' looks are kinds.
namespace Client::Ui
{
// 0x465950's text in a box of columns (0x467060's modes 2 and 5): from `firstColumn`, `width` columns wide. Not drawn
// at all when empty without a box.
struct OldBoxedText
{
    OldText text;
    bool drawn = false;
    std::int32_t firstColumn = 0;
    std::int32_t width = 0;
};

// 0x460970's row: the name and, with the place column on, the place.
struct FriendRowView
{
    OldRowBand band;
    OldText name;
    OldText place;
};

// 0x462a60's row: the window's title.
struct WindowRowView
{
    OldRowBand band;
    OldText title;
};

// 0x4641f0's row: the checkbox, the envelope (read or new), the sender, the date and the subject.
struct LetterRowView
{
    OldRowBand band;
    std::int32_t checkboxLeft = 0;
    std::int32_t checkboxTop = 0;
    bool selected = false;
    std::int32_t mailLeft = 0;
    std::int32_t mailTop = 0;
    bool read = false; // "leida": the opened envelope; otherwise "nueva"
    OldBoxedText sender;
    OldBoxedText date;
    OldBoxedText subject;
};

// The black under a tab's list (palette 7), and the columns' band with its lines over and under it.
struct TabChromeView
{
    float bottomLeft = 0.0f;
    float bottomTop = 0.0f;
    float bottomWidth = 0.0f;
    float bottomHeight = 0.0f;
    float barLeft = 0.0f;
    float barWidth = 0.0f;
    float barLineTop = 0.0f;
    float barTop = 0.0f;
    float barLowerLineTop = 0.0f;
};

// The lines between the columns and their marks on the band.
struct ColumnMarksView
{
    std::vector<float> separatorLefts;
    float separatorTop = 0.0f;
    float separatorHeight = 0.0f;
    float tickTop = 0.0f;
};

struct FriendsTabView
{
    TabChromeView chrome;
    OldListFrame frame;
    std::vector<FriendRowView> rows;
    std::vector<OldButtonView> buttons;
    ColumnMarksView marks;
    std::array<OldText, 2> titles;
};

struct WindowsTabView
{
    TabChromeView chrome;
    OldListFrame frame;
    std::vector<WindowRowView> rows;
    std::vector<OldButtonView> buttons;
    OldText title;
};

struct LettersTabView
{
    TabChromeView chrome;
    OldListFrame frame;
    std::vector<LetterRowView> rows;
    ColumnMarksView marks;
    std::int32_t allCheckboxLeft = 0;
    std::int32_t allCheckboxTop = 0;
    bool allChecked = false;
    std::int32_t mailLeft = 0;
    std::int32_t mailTop = 0;
    std::array<OldText, 3> titles;
    std::vector<OldButtonView> buttons;
};

struct CheckboxView
{
    std::int32_t left = 0;
    std::int32_t top = 0;
    bool checked = false;
};

// 0x4a2620: the tab on view, then the headers' black band, the headers, the line from 0x9f, the titles and the state.
struct FriendsWindowView
{
    std::int32_t current = 0;
    std::variant<std::monostate, FriendsTabView, WindowsTabView, LettersTabView> tab;
    float bandLeft = 0.0f;
    float bandTop = 0.0f;
    float bandWidth = 0.0f;
    std::int32_t headersLeft = 0;
    std::int32_t headersTop = 0;
    float lineLeft = 0.0f;
    float lineTop = 0.0f;
    float lineWidth = 0.0f;
    // The headers' titles with the one on view or under the mouse in white; none where the tab has no title.
    std::array<OldText, 3> titles;
    OldText stateText;
    CheckboxView stateCheckbox;
};

// A friend list (0x47a810 over 0x460970): its bar and its rows. The chat's members and its invite list.
struct FriendListView
{
    OldListFrame frame;
    std::vector<FriendRowView> rows;
};

// A text the game puts out at (x, y) with the DC's font and colors of this moment, in UTF-8 from the game's bytes.
[[nodiscard]] GAME_API OldText TextOfTheDc(const OldWindowDrawContext& context, std::int32_t x, std::int32_t y,
                                           std::string_view bytes);
} // namespace Client::Ui
