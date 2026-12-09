#pragma once

#include "ProfilerConfig.h"

#if MU_PROFILER_ENABLED
#include <string_view>
#include <tracy/Tracy.hpp>
#endif

// Tracy's zones, frame mark and plots. With MURET_PROFILER off, each macro is `static_cast<void>(0)` and evaluates
// none of its arguments, so a call costs nothing and the binary links no Tracy. On, Tracy collects nothing until its
// profiler connects (on-demand).
namespace Client::Diagnostics
{
// Whether this build has the zones; a test that needs them off reads it.
inline constexpr bool ProfilerEnabled = MU_PROFILER_ENABLED != 0;
} // namespace Client::Diagnostics

#if MU_PROFILER_ENABLED

// A zone named by a string literal, from here to the end of the scope. One zone macro per scope.
#define MU_PROFILE_ZONE(literal) ZoneScopedN(literal)

// A zone named at run time, from here to the end of the scope. Tracy copies the name. One zone macro per scope.
#define MU_PROFILE_ZONE_TEXT(text)                                                                                     \
    ZoneScoped;                                                                                                        \
    {                                                                                                                  \
        const std::string_view muZoneName = (text);                                                                    \
        ZoneName(muZoneName.data(), muZoneName.size());                                                                \
    }                                                                                                                  \
    static_cast<void>(0)

// The end of a presented frame.
#define MU_PROFILE_FRAME() FrameMark

// A value on a numeric plot named by a string literal.
#define MU_PROFILE_PLOT(literal, value) TracyPlot(literal, value)

#else

#define MU_PROFILE_ZONE(literal) static_cast<void>(0)
#define MU_PROFILE_ZONE_TEXT(text) static_cast<void>(0)
#define MU_PROFILE_FRAME() static_cast<void>(0)
#define MU_PROFILE_PLOT(literal, value) static_cast<void>(0)

#endif
