#include "Tables/Literals.h"

#include "Core/TextCodec.h"
#include "Tables/TextTable.h"

#include <format>
#include <span>
#include <string>

namespace Client::Tables
{
std::string Shown(const TextTable* texts, Literal literal)
{
    const LiteralWords& words = LiteralOf(literal);
    if (texts != nullptr)
    {
        if (const auto translation = texts->TranslationOf(std::format("literal:{}", words.name), words.korean))
            return std::string(*translation);
    }
    return Core::Decode(Core::TextEncoding::Windows1252, std::as_bytes(std::span(words.bytes)));
}
} // namespace Client::Tables
