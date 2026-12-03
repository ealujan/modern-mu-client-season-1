#include "App/LogOutputs.h"

#include "Core/FileSink.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/TeeSink.h"
#include "Diagnostics/CrashHandler.h"

#include <filesystem>
#include <memory>

namespace Client::App
{
LogOutputs::LogOutputs(Core::ILogSink& errorOutput, const std::filesystem::path& path,
                       Diagnostics::CrashHandler* crashHandler)
    : m_file(Core::FileSink::Open(path)),
      m_tee(m_file.HasValue() ? std::make_unique<Core::TeeSink>(errorOutput, *m_file.Value()) : nullptr),
      m_log(m_tee ? static_cast<Core::ILogSink&>(*m_tee) : errorOutput, Core::LogLevel::Info)
{
    if (!m_file.HasValue())
    {
        m_log.Warning("{}: el log sigue solo en stderr", m_file.Error());
        return;
    }
    if (crashHandler != nullptr && !crashHandler->SetLogFile(path))
    {
        m_log.Warning("la ruta del log es demasiado larga para el manejador de caídas");
    }
}

Core::Log& LogOutputs::Log()
{
    return m_log;
}
} // namespace Client::App
