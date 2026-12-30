#include "Ui/GameDialogs.h"

#include "Tables/ItemCode.h"
#include "Core/Expected.h"
#include "Core/Letters.h"
#include "Tables/DialogTable.h"
#include "Tables/TextTable.h"
#include "Ui/Dialogs.h"
#include "Ui/GameText.h"
#include "Crt/SprintfFormat.h"
#include "Ui/Widget.h"
#include "Kernel/ItemState.h"
#include "Tables/TextIndex.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Ui
{
namespace
{
namespace Codes = Tables::ItemCodes;

// 0x632e30
constexpr DialogButton MessageBoxButton{.state = 1, .x = 0x47, .y = 0x8c, .width = 0x46, .height = 0x15};
// 0x63374f..0x633779: 0x633300's two; the second starts at 3.
constexpr DialogButton FirstTextButton{.state = 1, .x = 0x15, .y = 0x5a, .width = 0x46, .height = 0x15};
constexpr DialogButton SecondTextButton{.state = 3, .x = 0x78, .y = 0x5a, .width = 0x46, .height = 0x15};
// 0x6337ea
constexpr std::int32_t ChaosCastleButtonsY = 0x78;
// 0x633794..0x6337e3: the 0xa8's three.
constexpr DialogButton LuckFirstButton{.state = 1, .x = 0x16, .y = 0x5c, .width = 0x31, .height = 0x10};
constexpr DialogButton LuckSecondButton{.state = 3, .x = 0x52, .y = 0x5c, .width = 0x31, .height = 0x10};
constexpr DialogButton LuckThirdButton{.state = 5, .x = 0x8e, .y = 0x5c, .width = 0x31, .height = 0x10};
// 0x63364e..0x6336b8: the fruit and, by its level 0 to 4 (the table at 0x633888), its name texts.
constexpr Tables::ItemCode Fruit = Codes::Fruit;
constexpr std::array<std::int64_t, 5> FruitNameTexts{168, 169, 167, 166, 1900};
// 0x6336d4: the text the 0xa8 puts after the name.
constexpr std::int64_t LuckText = 1901;
// 0x63344c..0x633564: the 0xa3's jewel mix texts: the jewel (bless or soul), the question when combining and when
// splitting, and the price of each.
constexpr std::int64_t BlessJewelText = static_cast<std::int64_t>(Tables::Texts::JewelOfBlessText);
constexpr std::int64_t SoulJewelText = static_cast<std::int64_t>(Tables::Texts::JewelOfSoulText);
constexpr std::int64_t MixQuestionText = 1809;
constexpr std::int64_t MixPriceText = 1810;
constexpr std::int64_t UnmixQuestionText = 1813;
constexpr std::int64_t UnmixPriceText = 1814;
// 0x633419..0x63342e and 0x6334a7: the question is split on the stack into 2 rows of 0x1e bytes ([ebp − 0x64]); the
// sprintf goes first to the 300 bytes at [ebp − 0x190].
constexpr std::size_t JewelRows = 2;
constexpr std::size_t JewelRowLetters = 0x1e;
constexpr std::size_t JewelQuestionLetters = 300;
// 0x62d779..0x62d7a4
constexpr std::int32_t ButtonOffsetX = 0xd5;
constexpr std::int32_t ButtonOffsetY = 0x3c;
// 0x419713 and 0x632f73: each answer's wsprintf buffer. "10) " and 63 bytes with their '\0' fit.
constexpr std::size_t AnswerBufferLetters = 0x48;

// 0x7d36a98 to 0x7d36ba2.
constexpr std::size_t DialogRowsRoom = DialogRowCount * DialogRowLetters;

// The strcpy from the place `start`. A translated text may pass the 7 rows: what does is dropped.
void PutInTheRows(DialogBoxState& box, std::size_t start, std::string_view text)
{
    if (start < DialogRowsRoom)
        box.rows.Put(start, Core::FirstLetters(text, DialogRowsRoom - 1 - start));
}

// What goes in a row that another one follows. A translated text of a row or more would show its start and then the
// next row's text, which has its own row: it is cut to the row. The original's runs on, and the last one too.
std::string_view AboveTheNextRow(const Tables::TextTable* texts, std::string_view text, bool last)
{
    if (last || texts == nullptr || !texts->Translated())
        return text;
    return Core::FirstLetters(text, DialogRowLetters - 1);
}

// 0x632c90 from row `firstRow`: each row with its '\0'. Returns how many it wrote.
Core::Expected<std::int32_t, std::string> SplitIntoRows(DialogBoxState& box, std::size_t firstRow,
                                                        std::string_view text, const Tables::TextTable* texts,
                                                        std::string_view where)
{
    const std::vector<std::string> lines = SplitIntoLines(text, DialogRowCount, DialogRowLetters);
    if (PassesTheBuffer(texts, firstRow + lines.size(), DialogRowCount + 1))
        return Core::Unexpected(std::format("{}: 0x632c90 escribe {} renglones desde el {} y pasa los 7 de "
                                            "0x7d36a98",
                                            where, lines.size(), firstRow));
    const std::size_t written = std::min(lines.size(), DialogRowCount - std::min(firstRow, DialogRowCount));
    for (std::size_t line = 0; line < written; ++line)
    {
        box.rows.Put((firstRow + line) * DialogRowLetters, lines[line]);
    }
    return static_cast<std::int32_t>(written);
}

Core::Expected<std::string_view, std::string> TextOf(const Tables::TextTable* texts, std::int64_t index,
                                                     std::string_view where)
{
    if (texts == nullptr)
        return Core::Unexpected(std::format("{}: sin Text.bmd", where));
    if (index < 0)
        return Core::Unexpected(std::format("{}: el texto {} lee antes de Text.bmd", where, index));
    const std::optional<std::string_view> text = TextAt(texts, static_cast<std::size_t>(index));
    if (!text)
        return Core::Unexpected(std::format("{}: el texto {} lee después de Text.bmd", where, index));
    return *text;
}

// 0x69fd9b(row, format, ...) from row `row`: what passes the 0x26 bytes goes on in the next, and what passes the 7
// fails.
Core::Expected<void, std::string> PrintIntoRow(DialogBoxState& box, std::size_t row, std::string_view text,
                                               const Tables::TextTable* texts, std::string_view where)
{
    const std::size_t start = row * DialogRowLetters;
    if (PassesTheBuffer(texts, start + Core::LettersIn(text), DialogRowsRoom))
        return Core::Unexpected(std::format("{}: el sprintf de {} bytes en el renglón {} pasa los 7 de 0x7d36a98",
                                            where, Core::LettersIn(text) + 1, row));
    PutInTheRows(box, start, text);
    return {};
}

// 0x633419..0x633525: the question and its price.
Core::Expected<void, std::string> WriteTheJewelMixText(DialogBoxState& box, const Tables::TextTable* texts,
                                                       const DialogTextArguments& arguments)
{
    const bool mixing = arguments.jewelMode == 0;
    auto name = TextOf(texts, arguments.jewelKind == 0 ? BlessJewelText : SoulJewelText, "0x63344c");
    if (!name.HasValue())
        return Core::Unexpected(std::move(name).Error());
    auto question = TextOf(texts, mixing ? MixQuestionText : UnmixQuestionText, "0x63348a");
    if (!question.HasValue())
        return Core::Unexpected(std::move(question).Error());
    auto price = TextOf(texts, mixing ? MixPriceText : UnmixPriceText, "0x633517");
    if (!price.HasValue())
        return Core::Unexpected(std::move(price).Error());
    // 0x63345d: the count (one byte); 0x63352f: the level + 1.
    const std::string asked =
        mixing ? Crt::Sprintf(question.Value(), name.Value(), static_cast<std::int32_t>(arguments.jewelCount))
               : Crt::Sprintf(question.Value(), name.Value(), arguments.jewelLevel + 1);
    if (PassesTheBuffer(texts, Core::LettersIn(asked), JewelQuestionLetters))
        return Core::Unexpected(std::format("0x63348a: el sprintf de {} bytes pasa los 300 de la pila de 0x633300",
                                            Core::LettersIn(asked) + 1));
    // 0x6334ad: at most 2 rows on the stack; the ones it does not write stay empty (their first 20 bytes at 0).
    const std::vector<std::string> lines = SplitIntoLines(asked, JewelRows, JewelRowLetters);
    for (std::size_t row = 0; row < JewelRows; ++row)
    {
        const std::string_view line = row < lines.size() ? std::string_view(lines[row]) : std::string_view{};
        if (auto copied = PrintIntoRow(box, row, line, texts, "0x6334f4"); !copied.HasValue())
            return copied;
    }
    const auto rows = static_cast<std::int32_t>(lines.size());
    if (auto printed = PrintIntoRow(box, static_cast<std::size_t>(rows),
                                    Crt::Sprintf(price.Value(), arguments.jewelPrice), texts, "0x633517");
        !printed.HasValue())
        return printed;
    box.lineCount = rows + 1;
    return {};
}

// 0x633644..0x633739: the dialogs' item name in the first row, sprintf of "( %s )" (or "( %s%s )" with the 1901 in
// the 0xa8) from the start of 0x7d36a98, and `lineCount` times the text `firstText` below (EBX does not advance in
// the loop at 0x633729, Q-C922; both callers pass 1). lineCount + 1 rows.
Core::Expected<void, std::string> WriteTheItemName(DialogBoxState& box, const Tables::TextTable* texts,
                                                   std::int32_t lineCount, std::int32_t firstText, std::int32_t id,
                                                   const Kernel::ItemState& item)
{
    std::string name;
    if (const std::uint32_t level = LevelOf(item); Tables::ItemCode{item.id} == Fruit && level < FruitNameTexts.size())
    {
        auto read = TextOf(texts, FruitNameTexts[level], "0x633670");
        if (!read.HasValue())
            return Core::Unexpected(std::move(read).Error());
        name = std::string(read.Value());
    }
    std::string first;
    if (id == ItemNameWithLuckDialog)
    {
        auto luck = TextOf(texts, LuckText, "0x6336d4");
        if (!luck.HasValue())
            return Core::Unexpected(std::move(luck).Error());
        first = std::format("( {}{} )", name, luck.Value());
    }
    else
        first = std::format("( {} )", name);
    const auto write = [&box, texts](std::size_t row, std::string_view text,
                                     std::string_view where) -> Core::Expected<void, std::string>
    {
        const std::size_t start = row * DialogRowLetters;
        if (PassesTheBuffer(texts, start + Core::LettersIn(text), DialogRowsRoom))
            return Core::Unexpected(std::format("{}: {} bytes en el renglón {} pasan los 7 de 0x7d36a98", where,
                                                Core::LettersIn(text) + 1, row));
        PutInTheRows(box, start, text);
        return {};
    };
    if (auto written = write(0, first, "0x6336e4"); !written.HasValue())
        return written;
    if (lineCount >= 1)
    {
        auto read = TextOf(texts, static_cast<std::int64_t>(firstText), "0x63372b");
        if (!read.HasValue())
            return Core::Unexpected(std::move(read).Error());
        for (std::int32_t row = 1; row <= lineCount; ++row)
        {
            if (auto written = write(static_cast<std::size_t>(row), read.Value(), "0x63372b"); !written.HasValue())
                return written;
        }
    }
    box.lineCount = lineCount + 1;
    return {};
}

// Every opener zeroes 0x7d368b8 before it writes its own, over the open dialog's if it has to wait.
void ResetTheButtons(DialogBoxState& box, DialogState& dialogs)
{
    box.buttons.fill(DialogButton{});
    RewriteTheDialog(dialogs);
}
} // namespace

std::string DialogRow(const DialogBoxState& box, std::size_t row)
{
    if (row >= DialogRowCount)
        return {};
    return box.rows.TextFrom(row * DialogRowLetters);
}

std::string DialogAnswer(const DialogBoxState& box, std::size_t row)
{
    if (row >= DialogAnswerRows)
        return {};
    return box.answers.TextFrom(row * DialogRowLetters);
}

namespace
{
// 0x419710 and 0x632f70 up to before their end: the text, the answers and their count.
Core::Expected<void, std::string> WriteTheDialog(DialogBoxState& box, const Tables::DialogTable* table,
                                                 const Tables::TextTable* texts, std::int32_t index,
                                                 std::string_view where)
{
    if (table == nullptr || table->size() != Tables::DialogCount)
        return Core::Unexpected(std::format("{}: sin Dialog.bmd", where));
    if (index < 0 || static_cast<std::size_t>(index) >= Tables::DialogCount)
        return Core::Unexpected(std::format("{}: el diálogo {} está fuera de los 200 de 0x7688ac0", where, index));
    const Tables::DialogRecord& dialog = (*table)[static_cast<std::size_t>(index)];
    box.dialogIndex = index;
    const std::string context = std::format("dialog:{}", index);
    const std::string text = Tables::WordsIn(texts, context, Tables::DialogTextOf(dialog, box.dataEncoding));
    const auto rows = SplitIntoRows(box, 0, text, texts, where);
    if (!rows.HasValue())
        return Core::Unexpected(rows.Error());
    box.lineCount = rows.Value();
    box.answers.Clear();
    box.answerCount = 0;
    std::int32_t answer = 0;
    // 0x41975f..0x4197d5: the count is read again each pass (LoadDialogTable allows no more than 10).
    for (; answer < dialog.answerCount; ++answer)
    {
        const std::string said =
            Tables::WordsIn(texts, std::format("{}:answer:{}", context, answer),
                            Tables::DialogAnswerOf(dialog, static_cast<std::size_t>(answer), box.dataEncoding));
        const std::string line = std::format("{}) {}", answer + 1, said);
        const std::vector<std::string> split = SplitIntoLines(line, 1, DialogRowLetters);
        box.answers.Put(static_cast<std::size_t>(answer) * DialogRowLetters, split.front());
        ++box.answerCount;
    }
    // 0x4197db..0x419829: with the count at 0 (not a negative one), "%d) %s" with the 609 and strcpy to the first row.
    if (dialog.answerCount == 0)
    {
        auto read = TextOf(texts, static_cast<std::int64_t>(NoAnswersText), where);
        if (!read.HasValue())
            return Core::Unexpected(std::move(read).Error());
        const std::string line = std::format("{}) {}", answer + 1, read.Value());
        // The wsprintf goes to the 0x48 bytes on the stack (EBP − 0x48); the strcpy, from the first row, always fits.
        if (PassesTheBuffer(texts, Core::LettersIn(line), AnswerBufferLetters))
            return Core::Unexpected(
                std::format("{}: el wsprintf de {} bytes pasa los 0x48 de la pila", where, Core::LettersIn(line) + 1));
        box.answers.Put(0, Core::FirstLetters(line, DialogAnswerRows * DialogRowLetters - 1));
        box.answerCount = 1;
    }
    return {};
}
} // namespace

Core::Expected<void, std::string> ShowTheQuestDialog(DialogBoxState& box, DialogState& dialogs,
                                                     const Tables::DialogTable* table, const Tables::TextTable* texts,
                                                     std::int32_t index)
{
    if (auto written = WriteTheDialog(box, table, texts, index, "0x419710"); !written.HasValue())
        return written;
    // 0x41982d: 0x6236f0(0).
    PushDialog(dialogs, 0);
    return {};
}

Core::Expected<void, std::string> OpenTheAnswersDialog(DialogBoxState& box, DialogState& dialogs,
                                                       const Tables::DialogTable* table, const Tables::TextTable* texts,
                                                       std::int32_t index)
{
    // 0x632f90..0x632fa3: buttons zeroed between the text and the answers (nothing after reads them).
    ResetTheButtons(box, dialogs);
    if (auto written = WriteTheDialog(box, table, texts, index, "0x632f70"); !written.HasValue())
        return written;
    if (dialogs.current != 0)
        dialogs.pending = AnswersDialog;
    else
        SetTheOpenDialog(dialogs, AnswersDialog);
    return {};
}

void OpenMessageBox(DialogBoxState& box, DialogState& dialogs, std::string_view text)
{
    // 0x632c90 from the first row never passes the 7.
    box.lineCount = SplitIntoRows(box, 0, text, nullptr, "0x632e3e").Value();
    ResetTheButtons(box, dialogs);
    box.buttons[0] = MessageBoxButton;
    if (dialogs.current != 0)
        dialogs.pending = MessageBoxDialog;
    else
        SetTheOpenDialog(dialogs, MessageBoxDialog);
}

namespace
{
// The texts `firstText + row` from `fromRow` to `lineCount` − 1, one strcpy each into its 0x26-byte row; a long one
// goes on in the next row. What would pass the 7 fails, like a missing text.
Core::Expected<void, std::string> CopyTheTexts(DialogBoxState& box, const Tables::TextTable* texts,
                                               std::int32_t firstText, std::int32_t fromRow, std::int32_t lineCount,
                                               std::string_view where)
{
    for (std::int32_t row = fromRow; row < lineCount; ++row)
    {
        auto read = TextOf(texts, static_cast<std::int64_t>(firstText) + row, where);
        if (!read.HasValue())
            return Core::Unexpected(std::move(read).Error());
        const std::string_view text = read.Value();
        const std::size_t start = static_cast<std::size_t>(row) * DialogRowLetters;
        if (PassesTheBuffer(texts, start + Core::LettersIn(text), DialogRowsRoom))
            return Core::Unexpected(std::format("{}: el strcpy del texto {} en el renglón {} pasa los 7 de 0x7d36a98",
                                                where, static_cast<std::int64_t>(firstText) + row, row));
        PutInTheRows(box, start, AboveTheNextRow(texts, text, row + 1 == lineCount));
    }
    return {};
}

// 0x633742..0x633816: buttons zeroed, the first and the second (with y = 0x78 in the 0x9a), and from 0x633818 the id
// through 0x6236f0, inline.
void ShowTheTextDialog(DialogBoxState& box, DialogState& dialogs, std::int32_t id)
{
    ResetTheButtons(box, dialogs);
    box.buttons[0] = FirstTextButton;
    box.buttons[1] = SecondTextButton;
    if (id == ItemNameWithLuckDialog)
    {
        box.buttons[0] = LuckFirstButton;
        box.buttons[1] = LuckSecondButton;
        box.thirdButton = LuckThirdButton;
    }
    else if (id == ChaosCastleDialog)
    {
        box.buttons[0].y = ChaosCastleButtonsY;
        box.buttons[1].y = ChaosCastleButtonsY;
    }
    PushDialog(dialogs, id);
}
} // namespace

Core::Expected<void, std::string> OpenTextDialog(DialogBoxState& box, DialogState& dialogs,
                                                 const Tables::TextTable* texts, std::int32_t lineCount,
                                                 std::int32_t firstText, std::int32_t id,
                                                 const Kernel::ItemState* dialogItem,
                                                 const DialogTextArguments* arguments)
{
    if (id == ItemNameDialog || id == ItemNameWithLuckDialog)
    {
        if (dialogItem == nullptr)
            return Core::Unexpected(std::format("0x63330f: el texto del diálogo {:#x} sin el ítem de 0x78a59c8", id));
        auto written = WriteTheItemName(box, texts, lineCount, firstText, id, *dialogItem);
        if (!written.HasValue())
            return written;
    }
    else if (id == MoneyTextDialog)
        return Core::Unexpected(std::string("0x63333d: el 0x99 escribe el zen tipeado (0x77f3b6c) con 0x5b1130: "
                                            "lo abre OpenTheMoneyTextDialog"));
    if (id == ServerTimeDialog)
    {
        if (arguments == nullptr)
            return Core::Unexpected(std::string("0x63340d: el texto del diálogo 0xa3 sin la mezcla de joyas"));
        if (auto written = WriteTheJewelMixText(box, texts, *arguments); !written.HasValue())
            return written;
    }
    else if (id == ChaosCastleDialog)
    {
        box.lineCount = 0;
        for (std::int32_t text = 0; text < lineCount; ++text)
        {
            auto read = TextOf(texts, static_cast<std::int64_t>(firstText) + text, "0x6333e9");
            if (!read.HasValue())
                return Core::Unexpected(std::move(read).Error());
            auto written = SplitIntoRows(box, static_cast<std::size_t>(box.lineCount), read.Value(), texts, "0x6333e9");
            if (!written.HasValue())
                return Core::Unexpected(std::move(written).Error());
            box.lineCount += written.Value();
        }
    }
    else if (id != ItemNameDialog && id != ItemNameWithLuckDialog && id != MoneyTextDialog)
    {
        // 0x633600..0x633638: one strcpy per text, 0x26 bytes apart; a long one goes on in the next row.
        if (auto copied = CopyTheTexts(box, texts, firstText, 0, lineCount, "0x633612"); !copied.HasValue())
            return copied;
        box.lineCount = lineCount;
    }
    ShowTheTextDialog(box, dialogs, id);
    return {};
}

Core::Expected<void, std::string> OpenTheMoneyTextDialog(DialogBoxState& box, DialogState& dialogs,
                                                         const Tables::TextTable* texts, std::int32_t lineCount,
                                                         std::int32_t firstText, std::string_view zen)
{
    // 0x633342..0x633367: sprintf(0x7d36a98, the text, the written zen), unbounded: a long one goes on in the rows
    // below, which the strcpy of the following ones overwrites.
    auto format = TextOf(texts, static_cast<std::int64_t>(firstText), "0x633367");
    if (!format.HasValue())
        return Core::Unexpected(std::move(format).Error());
    const std::string first = Crt::Sprintf(format.Value(), zen);
    if (PassesTheBuffer(texts, Core::LettersIn(first), DialogRowsRoom))
        return Core::Unexpected(
            std::format("0x633367: el sprintf del texto {} pasa los 7 renglones de 0x7d36a98", firstText));
    PutInTheRows(box, 0, AboveTheNextRow(texts, first, lineCount <= 1));
    // 0x63336c..0x63339e: with more than one row, the following texts from the second, each through the same sprintf
    // without arguments (0x633387), and the count.
    for (std::int32_t row = 1; row < lineCount; ++row)
    {
        auto read = TextOf(texts, static_cast<std::int64_t>(firstText) + row, "0x633387");
        if (!read.HasValue())
            return Core::Unexpected(std::move(read).Error());
        const std::string line = Crt::Sprintf(read.Value());
        const std::size_t start = static_cast<std::size_t>(row) * DialogRowLetters;
        if (PassesTheBuffer(texts, start + Core::LettersIn(line), DialogRowsRoom))
            return Core::Unexpected(std::format("0x633387: el sprintf del texto {} en el renglón {} pasa los 7 de "
                                                "0x7d36a98",
                                                static_cast<std::int64_t>(firstText) + row, row));
        PutInTheRows(box, start, AboveTheNextRow(texts, line, row + 1 == lineCount));
    }
    box.lineCount = lineCount;
    ShowTheTextDialog(box, dialogs, MoneyTextDialog);
    return {};
}

Core::Expected<void, std::string> OpenTheChaosCastleDialog(DialogBoxState& box, DialogState& dialogs,
                                                           std::span<const std::string_view> texts,
                                                           const Tables::TextTable* translated)
{
    box.lineCount = 0;
    for (const std::string_view text : texts)
    {
        auto written = SplitIntoRows(box, static_cast<std::size_t>(box.lineCount), text, translated, "0x6333e9");
        if (!written.HasValue())
            return Core::Unexpected(std::move(written).Error());
        box.lineCount += written.Value();
    }
    ResetTheButtons(box, dialogs);
    box.buttons[0] = FirstTextButton;
    box.buttons[1] = SecondTextButton;
    box.buttons[0].y = ChaosCastleButtonsY;
    box.buttons[1].y = ChaosCastleButtonsY;
    PushDialog(dialogs, ChaosCastleDialog);
    return {};
}

Rect BoxButtonBoxOf(const DialogButton& button)
{
    return {
        .x = button.x + ButtonOffsetX, .y = button.y + ButtonOffsetY, .width = button.width, .height = button.height};
}

std::int32_t StepTheDialogButtons(DialogBoxState& box, std::span<const Rect, 2> boxes, Point mouse, bool& click,
                                  bool& leftHeld)
{
    std::int32_t selected = -1;
    for (std::size_t index = 0; index < box.buttons.size(); ++index)
    {
        DialogButton& button = box.buttons[index];
        if (button.state < 1)
            continue;
        if (!boxes[index].ContainsClosed(mouse))
        {
            button.state = 1;
            continue;
        }
        button.state = 2;
        if (click)
        {
            click = false;
            selected = static_cast<std::int32_t>(index);
            leftHeld = false;
        }
    }
    return selected;
}

std::int32_t StepTheDialogButtons(DialogBoxState& box, Point mouse, bool& click, bool& leftHeld)
{
    const std::array<Rect, 2> boxes{BoxButtonBoxOf(box.buttons[0]), BoxButtonBoxOf(box.buttons[1])};
    return StepTheDialogButtons(box, boxes, mouse, click, leftHeld);
}

Core::Expected<void, std::string> StepTheDialogPages(DialogBoxState& box, const Tables::TextTable* texts, Point mouse,
                                                     bool click, const DialogArrowBoxes& arrows)
{
    if (click && arrows.previous.ContainsClosed(mouse))
    {
        // 0x62d834..0x62d846: DEC of a signed char; 0 or less stays 0.
        const auto previous = static_cast<std::int8_t>(box.page - 1);
        box.page = previous > 0 ? previous : std::int8_t{0};
    }
    else if (click && arrows.next.ContainsClosed(mouse))
    {
        // 0x62d89d..0x62d8b5: INC of a signed char; from the last, the last.
        const auto next = static_cast<std::int8_t>(box.page + 1);
        box.page = next < box.lastPage ? next : box.lastPage;
    }
    else
        return {};
    auto read = TextOf(texts, static_cast<std::int64_t>(box.pageText) + box.page, "0x62d8df");
    if (!read.HasValue())
        return Core::Unexpected(std::move(read).Error());
    auto written = SplitIntoRows(box, 0, read.Value(), texts, "0x62d8df");
    if (!written.HasValue())
        return Core::Unexpected(std::move(written).Error());
    box.lineCount = written.Value();
    return {};
}

std::int32_t DialogTextTop(const DialogBoxState& box, std::int32_t id)
{
    constexpr std::int32_t BoxTextRows = static_cast<std::int32_t>(DialogRowCount);
    constexpr std::int32_t BoxTextTop = 0x4c;
    const std::int32_t top = ((BoxTextRows - box.answerCount - box.lineCount) * DialogLineStep) / 2 + BoxTextTop;
    if (id == AnswersDialog)
        return std::max(top, AnswersDialogTopMinimum);
    return top;
}
} // namespace Client::Ui
