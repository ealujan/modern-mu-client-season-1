#pragma once

#include "Core/Expected.h"
#include "Data/DataError.h"

#include <cstddef>
#include <span>
#include <string>
#include <vector>

// The GameServer's text files read as its GetToken (ReadScript.h) reads them, from a file opened with fopen "r".
namespace Client::ServerData
{
enum class ScriptTokenKind
{
    Number,
    Name,
    Symbol,
};

struct ScriptToken
{
    ScriptTokenKind kind = ScriptTokenKind::Number;
    // The token's bytes, a quoted name with its quotes.
    std::size_t offset = 0;
    std::size_t length = 0;
    // A number's value, (int)(float)atof of its text.
    int number = 0;
    // A name's bytes without quotes, or a symbol's byte.
    std::string text;
};

// DataError::InvalidData where the GameServer reads something other than what the file seems to say: a byte 0xFF
// (EOF to its char) or 0x1A (the end of a text file), a byte of 0x80 or more outside a comment or a quoted name, a
// byte GetToken reads as an error, a '/' that does not start "//", a quote never closed, or a token that does not fit
// its 100-byte buffer.
Core::Expected<std::vector<ScriptToken>, Data::DataError> TokenizeServerScript(std::span<const std::byte> script);
} // namespace Client::ServerData
