#include "Gui/CursorWindow.h"

#include "Core/Expected.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiUnits.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Ui/CursorView.h"

#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace Client::GameGui
{
std::string_view KindOf(Ui::CursorKind kind)
{
    switch (kind)
    {
    case Ui::CursorKind::Normal:
        return "normal";
    case Ui::CursorKind::Pressed:
        return "apretado";
    case Ui::CursorKind::DoNotMove:
        return "no-mover";
    case Ui::CursorKind::PickUp:
        return "recoger";
    case Ui::CursorKind::Talk:
        return "hablar";
    case Ui::CursorKind::Lean:
        return "apoyarse";
    case Ui::CursorKind::Sit:
        return "sentarse";
    case Ui::CursorKind::Attack:
        return "atacar";
    case Ui::CursorKind::SiegeAttack:
        return "atacar-asedio";
    case Ui::CursorKind::Commands:
        return "comandos";
    case Ui::CursorKind::Repair:
        return "reparar";
    case Ui::CursorKind::RepairTurned:
        return "reparar-girado";
    case Ui::CursorKind::RepairUpright:
        return "reparar-derecho";
    }
    return "normal";
}

FrontEndFields<Ui::CursorView>::Fields FrontEndFields<Ui::CursorView>::Of(const Ui::CursorView& view)
{
    return Fields{.kind = std::string(KindOf(view.kind)),
                  .left = view.left,
                  .top = view.top,
                  .width = view.width,
                  .talkFrame = view.talkFrame};
}

std::span<const std::string_view> FrontEndFields<Ui::CursorView>::Zones()
{
    return {};
}

Core::Expected<std::unique_ptr<CursorWindow>, std::string> OpenTheCursorWindow(Gui::GuiHost& host)
{
    // Drawn last in every frame: the skin tools' debugger would show in it and in no other window.
    return CursorWindow::Open(host, "cursor", "cursor", Gui::GuiUnits::Reference, Gui::GuiDebugging::Never);
}

void DrawTheCursorWindow(CursorWindow& window, const Ui::CursorView& view, Render::Frame::SceneCanvas& canvas)
{
    const Render::CanvasTransform on = Render::ScreenLayout::For(canvas.screen).Transform(Render::Canvas::Projected);
    window.Show(view, on);
    canvas.flushSprites();
    window.Draw(on, canvas.gui);
    canvas.flushGui();
}
} // namespace Client::GameGui
