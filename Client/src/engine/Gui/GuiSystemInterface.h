#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/SystemInterface.h>

// What RmlUi asks of the system: the game's clock for its animations, the game's log for its messages, and where a
// path a document names is.
namespace Client::Gui
{
class GuiSystemInterface final : public Rml::SystemInterface
{
public:
    GuiSystemInterface(Core::IClock& clock, Core::Log& log);

    double GetElapsedTime() override;
    // "Data/..." stays as it is (GuiTextures reads it from the game's Data folder); any other path is the document's
    // folder's, as RmlUi joins it.
    void JoinPath(Rml::String& translatedPath, const Rml::String& documentPath, const Rml::String& path) override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;

private:
    Core::IClock& m_clock;
    Core::Log& m_log;
};
} // namespace Client::Gui
