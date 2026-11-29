#include "Project/ProjectError.h"

#include "Data/DataError.h"

#include <string_view>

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
} // namespace Client::Project
