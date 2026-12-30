#pragma once

#include "Core/Log.h"
#include "I18n/Catalog.h"

#include "support/FileBytes.h"
#include "support/GoldenDir.h"
#include "support/RecordingSink.h"
#include "Core/ILogSink.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
// The repository's lang/<language>.po, the one the client ships.
inline I18n::Catalog CommittedCatalog(const std::string& language)
{
    const auto path = RepoDir() / "Client" / "assets" / "Interface" / "lang" / (language + ".po");
    const std::optional<std::vector<char>> file = ReadFileBytes(path);
    EXPECT_TRUE(file.has_value()) << path;
    RecordingSink sink;
    Core::Log log(sink, Core::LogLevel::Debug);
    auto catalog = I18n::Catalog::Read(file ? std::string(file->begin(), file->end()) : std::string(), language, log);
    EXPECT_TRUE(catalog.HasValue());
    return std::move(catalog).Value();
}
} // namespace Client::Tests
