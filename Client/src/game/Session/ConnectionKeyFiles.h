#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Network/Connection.h"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// The keys of the GameServer connection, from the data folder: Enc1.dat for what goes out and Dec2.dat for what comes
// in, as WinMain loads them (0x4ba094 and 0x4ba0a3; CL4.4, "las claves"; 03-red-y-cifrado.md, "C3/C4"; Q-C41). App
// reads them, not Data, since the data layer's loaders take bytes and open no files. The original goes on without the
// key and its first C3 would divide by zero (Q-C41): here, with a server, a key that does not load stops before the
// window opens.
namespace Client::Session
{
inline constexpr std::string_view EncryptionKeyFileName = "Enc1.dat";
inline constexpr std::string_view DecryptionKeyFileName = "Dec2.dat";

// The two keys of `dataFolder`, looked up as the original asks for them ("Data\Enc1.dat"), ignoring case
// (Data::ResolveDataPath). Without a folder, or if either is missing, not a file, unreadable or does not load, the
// error names both files and what happened with each, without a byte of the key.
[[nodiscard]] GAME_API Core::Expected<Network::ConnectionKeys, std::string>
LoadConnectionKeys(const std::optional<std::filesystem::path>& dataFolder);
} // namespace Client::Session
