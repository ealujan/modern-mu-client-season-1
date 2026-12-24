#include "Diagnostics/CrashReporter.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>

// Client::Diagnostics::BugSplatDatabaseOf (ADR 0033): which URLs name a BugSplat database, and which one.
namespace
{
using Client::Diagnostics::BugSplatDatabaseOf;

TEST(CrashReporterTest, ReadsTheBugSplatDatabase)
{
    EXPECT_EQ(BugSplatDatabaseOf("https://muret.bugsplat.com/post/bp/crash/crashpad.php"),
              std::optional<std::string>("muret"));
    EXPECT_FALSE(BugSplatDatabaseOf("https://o1.ingest.sentry.io/api/1/minidump/?sentry_key=k").has_value());
    EXPECT_FALSE(BugSplatDatabaseOf("").has_value());
    EXPECT_FALSE(BugSplatDatabaseOf("http://muret.bugsplat.com/x").has_value());
}
} // namespace
