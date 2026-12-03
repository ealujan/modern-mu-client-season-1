#pragma once

// The SYSTEMTIME the original reads with GetLocalTime for the screenshot name (0x6381c7).
namespace Client::Core
{
struct LocalTime
{
    // wMonth, from 1 to 12.
    int month = 1;
    // wDay, from 1 to 31.
    int day = 1;
    // wHour, from 0 to 23.
    int hour = 0;
    // wMinute, from 0 to 59.
    int minute = 0;
};
} // namespace Client::Core
