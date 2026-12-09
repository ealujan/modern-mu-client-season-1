#include "Diagnostics/Profiler.h"

#include <gtest/gtest.h>

#include <string_view>

// Without MURET_PROFILER the zones, the frame mark and the plots compile to nothing.
TEST(ProfilerTest, OffCompilesToNothing)
{
    if (Client::Diagnostics::ProfilerEnabled)
    {
        GTEST_SKIP() << "a MURET_PROFILER build evaluates the arguments";
    }
    int evaluated = 0;
    const std::string_view name = "name";
    {
        MU_PROFILE_ZONE("test");
    }
    {
        MU_PROFILE_ZONE_TEXT((++evaluated, name));
    }
    MU_PROFILE_PLOT("plot", ++evaluated);
    MU_PROFILE_FRAME();

    EXPECT_EQ(evaluated, 0);
}
