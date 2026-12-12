#include "Gui/GuiVersion.h"

#include <RmlUi/Core/Core.h>

#include <string>

namespace Client::Gui
{
std::string RmlUiVersion()
{
    return Rml::GetVersion();
}
} // namespace Client::Gui
