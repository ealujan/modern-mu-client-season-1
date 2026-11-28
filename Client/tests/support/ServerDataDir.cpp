#include "support/ServerDataDir.h"

#include "Core/Environment.h"
#include "support/GoldenDir.h"

#include <filesystem>
#include <optional>

namespace
{
constexpr const char* ServerSampleDirVariable = "MU_CLIENT_SERVER_SAMPLE_DIR";
} // namespace

namespace Client::Tests
{
std::filesystem::path RepoServerDataDir()
{
    return std::filesystem::path(MU_CLIENT_REPO_SERVER_DATA_DIR);
}

std::optional<std::filesystem::path> ServerSampleDir()
{
    return GoldenDirFromValue(Core::ReadEnvironmentVariable(ServerSampleDirVariable));
}
} // namespace Client::Tests
