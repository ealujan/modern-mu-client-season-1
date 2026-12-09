#pragma once

#include "Core/Expected.h"
#include "Core/FileSink.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/TeeSink.h"

#include <filesystem>
#include <memory>
#include <string>

// Main's whole log: stderr and the file, through a tee, and the Log over them. It owns them in that order, so the Log
// dies first and what closes earlier can still write. If the file does not open, only stderr, with a warning.
namespace Client::App
{
class LogOutputs
{
public:
    // `errorOutput`, Main's stderr, which the startup log shares, outlives it.
    LogOutputs(Core::ILogSink& errorOutput, const std::filesystem::path& path);

    LogOutputs(const LogOutputs&) = delete;
    LogOutputs& operator=(const LogOutputs&) = delete;
    LogOutputs(LogOutputs&&) = delete;
    LogOutputs& operator=(LogOutputs&&) = delete;
    ~LogOutputs() = default;

    [[nodiscard]] Core::Log& Log();

private:
    Core::Expected<std::unique_ptr<Core::FileSink>, std::string> m_file;
    std::unique_ptr<Core::TeeSink> m_tee;
    Core::Log m_log;
};
} // namespace Client::App
