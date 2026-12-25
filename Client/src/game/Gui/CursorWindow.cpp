#include "Gui/CursorWindow.h"

#include "Ui/CursorView.h"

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
} // namespace Client::GameGui
