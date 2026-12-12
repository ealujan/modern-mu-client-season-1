#include "Gui/GuiSystemInterface.h"

#include "Core/IClock.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Gui/GuiTextures.h"

#include <RmlUi/Core/Log.h>
#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/SystemInterface.h>

#include <chrono>

namespace Client::Gui
{
namespace
{
Core::LogLevel LevelOf(Rml::Log::Type type)
{
    switch (type)
    {
    case Rml::Log::LT_ERROR:
    case Rml::Log::LT_ASSERT:
        return Core::LogLevel::Error;
    case Rml::Log::LT_WARNING:
        return Core::LogLevel::Warning;
    case Rml::Log::LT_DEBUG:
        return Core::LogLevel::Debug;
    default:
        return Core::LogLevel::Info;
    }
}
} // namespace

GuiSystemInterface::GuiSystemInterface(Core::IClock& clock, Core::Log& log) : m_clock(clock), m_log(log) {}

double GuiSystemInterface::GetElapsedTime()
{
    return std::chrono::duration<double>(m_clock.Now()).count();
}

void GuiSystemInterface::JoinPath(Rml::String& translatedPath, const Rml::String& documentPath, const Rml::String& path)
{
    if (IsDataSource(path))
    {
        translatedPath = path;
        return;
    }
    Rml::SystemInterface::JoinPath(translatedPath, documentPath, path);
}

bool GuiSystemInterface::LogMessage(Rml::Log::Type type, const Rml::String& message)
{
    m_log.Write(LevelOf(type), "RmlUi: " + message);
    return true;
}
} // namespace Client::Gui
