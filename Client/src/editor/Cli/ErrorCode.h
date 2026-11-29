#pragma once

#include "Project/ProjectError.h"

#include <array>
#include <cstdint>
#include <string_view>
#include <utility>

// muworld's error codes and exit codes, mutools' (the ai-native-cli skill's MuRet table).
namespace Client::Cli
{
enum class ErrorCode : std::uint8_t
{
    Usage,
    InvalidValue,
    NotEditable,
    FileNotFound,
    PointerNotFound,
    NotAProject,
    CorruptFile,
    StaleFile,
    TestFailed,
    NotEmpty,
    ChecksFailed,
    IoError,
    InternalError,
};

inline constexpr std::array<ErrorCode, 13> AllErrorCodes{
    ErrorCode::Usage,           ErrorCode::InvalidValue, ErrorCode::NotEditable,  ErrorCode::FileNotFound,
    ErrorCode::PointerNotFound, ErrorCode::NotAProject,  ErrorCode::CorruptFile,  ErrorCode::StaleFile,
    ErrorCode::TestFailed,      ErrorCode::NotEmpty,     ErrorCode::ChecksFailed, ErrorCode::IoError,
    ErrorCode::InternalError,
};

inline constexpr int ExitDone = 0;
inline constexpr int ExitFindings = 1;
inline constexpr int ExitUsage = 2;
inline constexpr int ExitNotFound = 20;
inline constexpr int ExitPrecondition = 30;
inline constexpr int ExitInternal = 70;

// What each exit code means, for the description.
inline constexpr std::array<std::pair<int, std::string_view>, 6> ExitCodeMeanings{{
    {ExitDone, "done"},
    {ExitFindings, "done, with new findings (check) or differences (roundtrip)"},
    {ExitUsage, "bad usage, or a value that does not fit its field"},
    {ExitNotFound, "a file, project or pointer that does not exist"},
    {ExitPrecondition, "a precondition failed: corrupt file, stale original, a JSON Patch test that did not hold, a "
                       "folder that is not empty, new errors, a disk error"},
    {ExitInternal, "a bug in the tool: report the command"},
}};

// "USAGE", "INVALID_VALUE", as mutools spells its own.
[[nodiscard]] std::string_view ErrorCodeName(ErrorCode code) noexcept;
[[nodiscard]] int ExitCodeOf(ErrorCode code) noexcept;
[[nodiscard]] ErrorCode ErrorCodeOf(Project::ProjectErrorKind kind) noexcept;
} // namespace Client::Cli
