#include "Cli/ErrorCode.h"

#include "Project/ProjectError.h"

#include <string_view>

namespace Client::Cli
{
std::string_view ErrorCodeName(ErrorCode code) noexcept
{
    switch (code)
    {
    case ErrorCode::Usage:
        return "USAGE";
    case ErrorCode::InvalidValue:
        return "INVALID_VALUE";
    case ErrorCode::NotEditable:
        return "NOT_EDITABLE";
    case ErrorCode::FileNotFound:
        return "FILE_NOT_FOUND";
    case ErrorCode::PointerNotFound:
        return "POINTER_NOT_FOUND";
    case ErrorCode::NotAProject:
        return "NOT_A_PROJECT";
    case ErrorCode::CorruptFile:
        return "CORRUPT_FILE";
    case ErrorCode::StaleFile:
        return "STALE_FILE";
    case ErrorCode::TestFailed:
        return "TEST_FAILED";
    case ErrorCode::NotEmpty:
        return "NOT_EMPTY";
    case ErrorCode::ChecksFailed:
        return "CHECKS_FAILED";
    case ErrorCode::IoError:
        return "IO_ERROR";
    case ErrorCode::InternalError:
        break;
    }
    return "INTERNAL_ERROR";
}

int ExitCodeOf(ErrorCode code) noexcept
{
    switch (code)
    {
    case ErrorCode::Usage:
    case ErrorCode::InvalidValue:
    case ErrorCode::NotEditable:
        return ExitUsage;
    case ErrorCode::FileNotFound:
    case ErrorCode::PointerNotFound:
    case ErrorCode::NotAProject:
        return ExitNotFound;
    case ErrorCode::InternalError:
        return ExitInternal;
    case ErrorCode::CorruptFile:
    case ErrorCode::StaleFile:
    case ErrorCode::TestFailed:
    case ErrorCode::NotEmpty:
    case ErrorCode::ChecksFailed:
    case ErrorCode::IoError:
        break;
    }
    return ExitPrecondition;
}

ErrorCode ErrorCodeOf(Project::ProjectErrorKind kind) noexcept
{
    switch (kind)
    {
    case Project::ProjectErrorKind::NotFound:
        return ErrorCode::FileNotFound;
    case Project::ProjectErrorKind::NotAProject:
        return ErrorCode::NotAProject;
    case Project::ProjectErrorKind::NotEmpty:
        return ErrorCode::NotEmpty;
    case Project::ProjectErrorKind::Corrupt:
        return ErrorCode::CorruptFile;
    case Project::ProjectErrorKind::StaleOriginal:
        return ErrorCode::StaleFile;
    case Project::ProjectErrorKind::ChecksFailed:
        return ErrorCode::ChecksFailed;
    case Project::ProjectErrorKind::InsideTheOriginals:
        return ErrorCode::InvalidValue;
    case Project::ProjectErrorKind::Io:
        break;
    }
    return ErrorCode::IoError;
}
} // namespace Client::Cli
