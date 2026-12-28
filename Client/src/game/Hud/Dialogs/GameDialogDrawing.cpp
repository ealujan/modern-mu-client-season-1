#include "Hud/Dialogs/GameDialogDrawing.h"

#include "Hud/Dialogs/GameDialogFill.h"
#include "Ui/DialogView.h"

#include "Core/Expected.h"
#include "Kernel/HudState.h"
#include "Kernel/WorldState.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Hud/Dialogs/GameDialogSteps.h"
#include "Ui/GameHudContext.h"
#include "Ui/Dialogs.h"
#include "Hud/ModuleStates.h"

#include <cstdint>
#include <format>
#include <string>
#include <string_view>

namespace Client::Hud::Dialogs
{
namespace
{
// 0x62dba1 and 0x62db9b: the text colors (0x6c8e5c at −1 and 0x6c8e64 at 0).
constexpr Render::Text::TextColors DialogTextColors{.text = Render::PackedColor{0xffffffffu}};

// The stop of a dialog that is not from CL8, with the wave of its step.
Core::Unexpected<std::string> CutTheDialog(std::int32_t id)
{
    const DialogRoute route = DialogRouteOf(id);
    std::string_view wave = "CL9";
    if (route.step == DialogStep::Cut)
        wave = route.wave;
    return Core::Unexpected(std::format("0x62db60: el dibujo del diálogo {:#x} es de la {}", id, wave));
}

// The port always gets a filled view, so that a document hides.
Core::Expected<void, std::string> ShowTheFilledDialog(Ui::GameHudContext& context, const ModuleStates& states)
{
    Ui::DialogView view;
    const auto filled = FillTheOpenDialog(context, states, view);
    const Ui::DialogPorts* ports = states.dialogs;
    if (filled.HasValue() && ports != nullptr && ports->show)
        ports->show(view);
    return filled;
}
} // namespace

Core::Expected<void, std::string> DrawTheGameDialogs(Ui::GameHudContext& context, const ModuleStates& states)
{
    const std::int32_t id = context.world.Dialogs().current;
    if (FillsTheDialog(id))
        return ShowTheFilledDialog(context, states);
    // 0x62db60..0x62dba1: 0x6c8e70 at 0x100 (read by 0x553ae0, which does not run here), the normal font in the DC and
    // the text colors.
    context.hud.dcFont = Render::Text::FontKind::Normal;
    context.hud.textColors = DialogTextColors;
    return CutTheDialog(id);
}
} // namespace Client::Hud::Dialogs
