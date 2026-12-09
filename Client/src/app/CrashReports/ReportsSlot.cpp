#include "CrashReports/ReportsSlot.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
// No min and max macros from <windows.h>, which clobber std::min, and nothing the file API does not need.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace Client::CrashReports
{
namespace
{
constexpr const char* LockFileName = "lock";
} // namespace

// An open lock file that nobody else can hold. The lock goes when the handle closes, also if the process dies.
struct ReportsSlot::Lock
{
#ifdef _WIN32
    // Opened with no sharing: a second open of the file, by this process or another, fails while this one is open.
    // CreateFileW's handle is not inheritable (no security attributes), so the handler process never holds it.
    static std::unique_ptr<Lock> Acquire(const std::filesystem::path& file)
    {
        const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                                          FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle == INVALID_HANDLE_VALUE)
        {
            return nullptr;
        }
        return std::unique_ptr<Lock>(new Lock(handle));
    }

    ~Lock()
    {
        CloseHandle(handle);
    }

    explicit Lock(HANDLE opened) : handle(opened) {}

    HANDLE handle;
#else
    // flock on the open file, not fcntl: it conflicts between two opens of the file even inside one process. The
    // descriptor is close-on-exec, so the handler (an exec) never holds it.
    static std::unique_ptr<Lock> Acquire(const std::filesystem::path& file)
    {
        const int descriptor = open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
        if (descriptor < 0)
        {
            return nullptr;
        }
        if (flock(descriptor, LOCK_EX | LOCK_NB) != 0)
        {
            close(descriptor);
            return nullptr;
        }
        return std::unique_ptr<Lock>(new Lock(descriptor));
    }

    ~Lock()
    {
        close(descriptor);
    }

    explicit Lock(int opened) : descriptor(opened) {}

    int descriptor;
#endif
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
};

ReportsSlot::ReportsSlot(std::filesystem::path folder, std::unique_ptr<Lock> lock)
    : m_folder(std::move(folder)), m_lock(std::move(lock))
{
}

ReportsSlot::~ReportsSlot() = default;
ReportsSlot::ReportsSlot(ReportsSlot&&) noexcept = default;
ReportsSlot& ReportsSlot::operator=(ReportsSlot&&) noexcept = default;

std::optional<ReportsSlot> ReportsSlot::Take(const std::filesystem::path& root)
{
    for (std::size_t number = 0; number < MaxReportSlots; ++number)
    {
        const std::filesystem::path folder = root / std::to_string(number);
        std::error_code error;
        std::filesystem::create_directories(folder, error);
        if (error)
        {
            continue;
        }
        if (std::unique_ptr<Lock> lock = Lock::Acquire(folder / LockFileName))
        {
            return ReportsSlot(folder, std::move(lock));
        }
    }
    return std::nullopt;
}

const std::filesystem::path& ReportsSlot::Folder() const
{
    return m_folder;
}
} // namespace Client::CrashReports
