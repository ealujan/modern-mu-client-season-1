#pragma once

#include "Core/TextCodec.h"

namespace Client::Kernel
{
// The code pages of the texts that come from outside: [Server] TextEncoding for what the server sends and reads, and
// [Data] TextEncoding for the original's tables. Windows-1252, the original's on a Western PC, until the client's
// configuration says otherwise.
struct TextEncodings
{
    Core::TextEncoding server = Core::TextEncoding::Windows1252;
    Core::TextEncoding data = Core::TextEncoding::Windows1252;
};
} // namespace Client::Kernel
