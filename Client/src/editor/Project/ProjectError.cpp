#include "Project/ProjectError.h"

#include "Data/DataError.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <utility>

namespace Client::Project
{
std::string_view DataErrorName(Data::DataError error)
{
    switch (error)
    {
    case Data::DataError::FileTooShort:
        return "FileTooShort";
    case Data::DataError::ChecksumMismatch:
        return "ChecksumMismatch";
    case Data::DataError::WrongWorld:
        return "WrongWorld";
    case Data::DataError::UnexpectedSize:
        return "UnexpectedSize";
    case Data::DataError::InvalidData:
        break;
    }
    return "InvalidData";
}

ProjectError MakeError(ProjectErrorKind kind, const std::filesystem::path& path, std::string message)
{
    return {kind, std::move(message), path, {}};
}
} // namespace Client::Project
