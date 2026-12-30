#include "Tooltips/TooltipWriter.h"

#include "I18n/Catalog.h"
#include "Tables/TextTable.h"
#include "Tooltips/TooltipLines.h"
#include "Ui/GameText.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Tooltips
{
TooltipWriter::TooltipWriter(TooltipLines& lines, const Tables::TextTable* texts)
    : TooltipWriter(lines, texts, lines.next, lines.halves)
{
}

TooltipWriter::TooltipWriter(TooltipLines& lines, const Tables::TextTable* texts, std::int32_t& next)
    : TooltipWriter(lines, texts, next, lines.halves)
{
}

TooltipWriter::TooltipWriter(TooltipLines& lines, const Tables::TextTable* texts, std::int32_t& next,
                             std::int32_t& halves)
    : m_lines(lines), m_next(next), m_halves(halves), m_texts(texts)
{
}

void TooltipWriter::At(std::string_view where)
{
    m_where = where;
}

bool TooltipWriter::Failed() const
{
    return !m_error.empty();
}

const std::string& TooltipWriter::Error() const
{
    return m_error;
}

void TooltipWriter::Fail(std::string error)
{
    if (m_error.empty())
        m_error = std::move(error);
}

std::string_view TooltipWriter::Text(std::size_t index)
{
    const std::optional<std::string_view> text = Ui::TextAt(m_texts, index);
    if (!text)
    {
        Fail(std::format("{}: sin el texto {} de Text.bmd", m_where, index));
        return {};
    }
    return *text;
}

bool TooltipWriter::TakesArguments(std::size_t index) const
{
    return m_texts != nullptr && I18n::TakesArguments(Tables::RecordOr(*m_texts, index));
}

bool TooltipWriter::Inside()
{
    if (Failed())
        return false;
    if (m_next >= 0 && m_next < static_cast<std::int32_t>(TooltipLineCount))
        return true;
    Fail(std::format("{}: el renglón {} del tooltip cae fuera de los 30 de 0x78793c8 (el original escribe sobre lo que "
                     "sigue, el ítem del cursor en 0x7879f80)",
                     m_where, m_next));
    return false;
}

std::string* TooltipWriter::Current()
{
    if (!Inside())
        return nullptr;
    return &m_lines.text[static_cast<std::size_t>(m_next)];
}

void TooltipWriter::Color(std::int32_t color)
{
    if (Inside())
        m_lines.colors[static_cast<std::size_t>(m_next)] = color;
}

void TooltipWriter::Bold(std::int32_t bold)
{
    if (Inside())
        m_lines.bold[static_cast<std::size_t>(m_next)] = bold;
}

void TooltipWriter::Next()
{
    if (!Failed())
        ++m_next;
}

void TooltipWriter::Back()
{
    if (!Failed())
        --m_next;
}

void TooltipWriter::AddHalf()
{
    if (!Failed())
        ++m_halves;
}

void TooltipWriter::NewLine()
{
    Print("\n");
    Next();
    AddHalf();
}

std::int32_t TooltipWriter::Count() const
{
    return m_next;
}

void TooltipWriter::SetCount(std::int32_t count)
{
    if (!Failed())
        m_next = count;
}

std::int32_t TooltipWriter::Halves() const
{
    return m_halves;
}

TooltipLines& TooltipWriter::Lines()
{
    return m_lines;
}

const Tables::TextTable* TooltipWriter::Texts() const
{
    return m_texts;
}
} // namespace Client::Tooltips
