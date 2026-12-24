#pragma once

#include "Core/IClock.h"
#include "Core/Log.h"

#include <RmlUi/Config/Config.h>
#include <RmlUi/Core/Log.h>
#include <RmlUi/Core/SystemInterface.h>

#include <optional>
#include <string>
#include <vector>

// What RmlUi asks of the system: the game's clock for its animations, the game's log for its messages, and where a
// path a document names is.
namespace Client::Gui
{
class GuiSystemInterface final : public Rml::SystemInterface
{
public:
    GuiSystemInterface(Core::IClock& clock, Core::Log& log);

    double GetElapsedTime() override;
    // "Data/..." and "straight:Data/..." stay as they are (GuiTextures reads them from the game's Data folder); any
    // other path is the document's folder's, as RmlUi joins it.
    void JoinPath(Rml::String& translatedPath, const Rml::String& documentPath, const Rml::String& path) override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;

    // From here on RmlUi's warnings and errors are kept, as well as logged: the host calls it before a document loads,
    // and one that has any did not load as written.
    void KeepProblems();
    // The ones kept since KeepProblems, which stops keeping them.
    [[nodiscard]] std::vector<std::string> TakeProblems();

private:
    Core::IClock& m_clock;
    Core::Log& m_log;
    std::optional<std::vector<std::string>> m_problems;
};
} // namespace Client::Gui
