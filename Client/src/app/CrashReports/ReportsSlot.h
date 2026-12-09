#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>

// The folder of one client's crash reports. Two clients that run at once must not share a Crashpad database: its
// "uploads enabled" flag belongs to the whole database, and every handler scans every pending report, so one client
// could upload a login-scene or local crash of the other. Each client takes the first free `<root>/<n>` and holds an
// exclusive lock on a file in it until the process ends (or the slot is destroyed).
namespace Client::CrashReports
{
// How many clients can keep their reports at the same time; a ninth runs without reports.
inline constexpr std::size_t MaxReportSlots = 8;

class ReportsSlot
{
public:
    // The first of the folders `root/0` to `root/<MaxReportSlots - 1>` whose lock file no other process or slot holds,
    // created if it did not exist. Empty if all are held or none can be made.
    [[nodiscard]] static std::optional<ReportsSlot> Take(const std::filesystem::path& root);

    ~ReportsSlot();
    ReportsSlot(ReportsSlot&&) noexcept;
    ReportsSlot& operator=(ReportsSlot&&) noexcept;
    ReportsSlot(const ReportsSlot&) = delete;
    ReportsSlot& operator=(const ReportsSlot&) = delete;

    [[nodiscard]] const std::filesystem::path& Folder() const;

private:
    struct Lock;

    ReportsSlot(std::filesystem::path folder, std::unique_ptr<Lock> lock);

    std::filesystem::path m_folder;
    std::unique_ptr<Lock> m_lock;
};
} // namespace Client::CrashReports
