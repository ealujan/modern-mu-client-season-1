#pragma once

// Only in a death test's child: Linux must not send its deliberate crash to systemd-coredump/DrKonqi.
// The Crashpad handler still writes its minidump. It does not change the desktop's settings.
namespace Client::Tests
{
[[nodiscard]] bool SuppressSystemCrashReports();
} // namespace Client::Tests
