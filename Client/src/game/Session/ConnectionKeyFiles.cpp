#include "Session/ConnectionKeyFiles.h"

#include "Core/ErrorText.h"
#include "Core/Expected.h"
#include "Core/PathText.h"
#include "Data/DataPath.h"
#include "Network/Connection.h"
#include "Crypto/CryptoError.h"
#include "Crypto/SimpleModulusKeyFile.h"

#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Session
{
namespace
{
using Core::Unexpected;

// The most read of each file. The loader looks at the first KeyFileSize bytes and not past them, like the original:
// with the limit, a huge file is not read whole.
constexpr std::size_t MaxKeyFileRead = 4096;

// The start of `name` in `folder`, or what happened with it, without its contents.
Core::Expected<std::vector<std::byte>, std::string> ReadKeyFile(const std::filesystem::path& folder,
                                                                std::string_view name)
{
    std::error_code error;
    const std::optional<std::filesystem::path> path = Data::ResolveDataPath(folder, name, error);
    if (!path)
    {
        if (error)
        {
            return Unexpected(std::format("no se pudo buscar {}: {}", name, Core::ErrorText(error)));
        }
        return Unexpected(std::format("no está {}", name));
    }
    const std::filesystem::file_status status = std::filesystem::status(*path, error);
    if (error)
    {
        return Unexpected(std::format("no se pudo leer {}: {}", name, Core::ErrorText(error)));
    }
    if (!std::filesystem::is_regular_file(status))
    {
        return Unexpected(std::format("{} no es un archivo", name));
    }
    std::ifstream file(*path, std::ios::binary);
    std::vector<char> text(MaxKeyFileRead);
    file.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!file.is_open() || file.bad())
    {
        return Unexpected(std::format("no se pudo leer {}", name));
    }
    text.resize(static_cast<std::size_t>(file.gcount()));
    const std::span<const std::byte> bytes = std::as_bytes(std::span(text));
    return std::vector<std::byte>(bytes.begin(), bytes.end());
}

// Reads `name` and loads it with `load` (LoadEncryptionKey or LoadDecryptionKey).
template <typename Key>
Core::Expected<Key, std::string> LoadKey(const std::filesystem::path& folder, std::string_view name,
                                         Core::Expected<Key, Crypto::CryptoError> (*load)(std::span<const std::byte>))
{
    const auto file = ReadKeyFile(folder, name);
    if (!file.HasValue())
    {
        return Unexpected(file.Error());
    }
    auto key = load(file.Value());
    if (!key.HasValue())
    {
        return Unexpected(std::format("{} no carga: {}", name, Crypto::CryptoErrorText(key.Error())));
    }
    return std::move(key).Value();
}
} // namespace

// Both load before reporting, so the error says what happened with each.
Core::Expected<Network::ConnectionKeys, std::string>
LoadConnectionKeys(const std::optional<std::filesystem::path>& dataFolder)
{
    if (!dataFolder)
    {
        return Unexpected(std::format("con un servidor hacen falta las claves de la conexión, {} y {}, de la "
                                      "carpeta de datos: dala con [Data] Path en la config o con --data",
                                      EncryptionKeyFileName, DecryptionKeyFileName));
    }
    auto encryption = LoadKey(*dataFolder, EncryptionKeyFileName, Crypto::LoadEncryptionKey);
    auto decryption = LoadKey(*dataFolder, DecryptionKeyFileName, Crypto::LoadDecryptionKey);
    if (!encryption.HasValue() || !decryption.HasValue())
    {
        std::string problems;
        for (const std::string* problem : {encryption.HasValue() ? nullptr : &encryption.Error(),
                                           decryption.HasValue() ? nullptr : &decryption.Error()})
        {
            if (problem != nullptr)
            {
                problems += (problems.empty() ? "" : "; ") + *problem;
            }
        }
        return Unexpected(std::format("no cargan las claves de la conexión, {} y {}, de la carpeta de datos {}: {}",
                                      EncryptionKeyFileName, DecryptionKeyFileName, Core::PathText(*dataFolder),
                                      problems));
    }
    return Network::ConnectionKeys{std::move(encryption).Value(), std::move(decryption).Value()};
}
} // namespace Client::Session
