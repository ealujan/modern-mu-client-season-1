#include "App/LogOutputs.h"

#include "Core/Log.h"
#include "Core/ILogSink.h"

#include "support/RecordingSink.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

// Client::App::LogOutputs: Main's log goes to stderr (here a recording sink) and to the file; if the file does not
// open, only to stderr, with a warning.
namespace
{
using Client::App::LogOutputs;
using Client::Core::LogLevel;
using Client::Tests::RecordingSink;
using Client::Tests::TemporaryFolder;

std::string FileText(const std::filesystem::path& path)
{
    std::ifstream file(path);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

TEST(LogOutputsTest, ALineGoesToStderrAndToTheFile)
{
    const TemporaryFolder folder("log-outputs");
    const std::filesystem::path path = folder.Path() / "muret-client.log";
    RecordingSink errors;
    {
        LogOutputs outputs(errors, path, nullptr);
        outputs.Log().Info("MuRet Client arranca");
    }

    ASSERT_EQ(errors.lines.size(), 1u);
    EXPECT_EQ(errors.levels[0], LogLevel::Info);
    EXPECT_NE(FileText(path).find("MuRet Client arranca"), std::string::npos) << FileText(path);
}

// The file's folder is a file: FileSink::Open fails and the log stays on stderr.
TEST(LogOutputsTest, AFileThatDoesNotOpenLeavesOnlyStderrWithAWarning)
{
    const TemporaryFolder folder("log-outputs-sin-archivo");
    const std::filesystem::path blocker = folder.Path() / "no-es-carpeta";
    std::ofstream(blocker) << "x";
    RecordingSink errors;

    LogOutputs outputs(errors, blocker / "muret-client.log", nullptr);
    outputs.Log().Info("sigue");

    ASSERT_EQ(errors.lines.size(), 2u);
    EXPECT_EQ(errors.levels[0], LogLevel::Warning);
    EXPECT_NE(errors.lines[0].find(": el log sigue solo en stderr"), std::string::npos) << errors.lines[0];
    EXPECT_EQ(errors.lines[1], "[info] sigue");
}
} // namespace
