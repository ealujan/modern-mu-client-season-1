#pragma once

#include <filesystem>
#include <optional>

// The server's map files the world editor reads: the repo's clean copy, Client/assets/ServerData, and the research
// sample (client-research/mu-golden/servidor-en-uso-vm2003/ of EmaNLJN/mu-server-repack-research-102i), outside Git.
// MU_CLIENT_SERVER_SAMPLE_DIR points to the sample, with GoldenDirFromValue's rule: unset or empty, the test is
// skipped; a path that is not a folder fails it.
namespace Client::Tests
{
// Client/assets/ServerData.
std::filesystem::path RepoServerDataDir();

// MU_CLIENT_SERVER_SAMPLE_DIR's value, or std::nullopt if it is unset or empty.
std::optional<std::filesystem::path> ServerSampleDir();
} // namespace Client::Tests
