#include "Core/StderrSink.h"

#include "Core/ConsoleText.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "support/TemporaryFile.h"

#include <gtest/gtest.h>

namespace
{
using Client::Core::Log;
using Client::Core::LogLevel;
using Client::Core::StderrSink;
using Client::Core::WriteText;
using Client::Tests::OpenTemporaryFile;
using Client::Tests::ReadAll;

TEST(StderrSinkTest, WritesOneLinePerMessage)
{
    const auto output = OpenTemporaryFile();
    ASSERT_NE(output, nullptr);
    StderrSink sink(output.get());
    Log log(sink, LogLevel::Info);

    log.Info("uno");
    log.Error("dos {}", 2);

    EXPECT_EQ(ReadAll(output.get()), "[info] uno\n[error] dos 2\n");
}

TEST(ConsoleTextTest, WriteTextToAFileKeepsTheUtf8Bytes)
{
    const auto output = OpenTemporaryFile();
    ASSERT_NE(output, nullptr);

    WriteText(output.get(), "l\xC3\xADnea");

    EXPECT_EQ(ReadAll(output.get()), "l\xC3\xADnea");
}
} // namespace
