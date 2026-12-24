#pragma once

#include "Core/Expected.h"

#include <filesystem>
#include <span>
#include <string>

namespace Client::App
{
struct ConfigChange
{
    std::string section;
    std::string key;
    std::string value;
};

// Sets each change in the config file and keeps every other byte: comments, blank lines, unknown keys, the order, the
// BOM and the line ends (CR LF if the file uses them). Sections and keys are matched like Config.cpp reads them,
// without case; the value is replaced where it is, and a comment after it stays. A missing key goes after the last line
// of its section, a missing section at the end of the file, and a missing file is created. The result goes to a
// temporary file in the same folder that is renamed over the original, so a failure leaves the original as it was.
[[nodiscard]] Core::Expected<void, std::string> WriteConfigChanges(const std::filesystem::path& file,
                                                                   std::span<const ConfigChange> changes);
} // namespace Client::App
