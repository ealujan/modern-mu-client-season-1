#pragma once

#include "Core/Expected.h"
#include "FrontEnd/SelectionViews.h"
#include "FrontEnd/LoginViews.h"
#include "GameApi.h"
#include "Gui/CursorWindow.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Gui/SelectionFields.h" // IWYU pragma: keep, the views' FrontEndFields
#include "Ui/NoticeWindow.h"

#include <memory>
#include <string>

// The character selection's season1 documents (front end Task 6): one document and one model for each window, drawn at
// its own turn of the frame. The documents take no input: the windows keep their steps, their buttons and their text
// field, and read their places back from the documents' zones. All are written in the pixels of their canvas's area
// (Gui::GuiUnits::AreaPixels): the windows on the scene's grown canvas, the balloons on the projected one. The Esc
// window and the notice are the login's documents (menu and aviso), opened on models of the selection's own.
namespace Client::GameGui
{
struct GAME_API SelectionWindows
{
    // All open or none: the first that does not open is the error, and the ones opened before it close. `host`
    // outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<SelectionWindows>, std::string> Open(Gui::GuiHost& host);

    std::unique_ptr<FrontEndWindow<FrontEnd::SelectionBarView>> bar;      // seleccion, "selection"
    std::unique_ptr<FrontEndWindow<FrontEnd::CreateBaseView>> createBase; // crear-fondo, "createBase"
    std::unique_ptr<FrontEndWindow<FrontEnd::CreateView>> create;         // crear, "create"
    std::unique_ptr<FrontEndWindow<FrontEnd::BalloonsView>> balloons;     // globos-seleccion, "balloons"
    std::unique_ptr<FrontEndWindow<FrontEnd::EscapeView>> menu;           // menu, "menu"
    std::unique_ptr<FrontEndWindow<Ui::NoticeView>> notice;               // aviso, "notice"
    std::unique_ptr<CursorWindow> cursor;                                 // cursor, "cursor"
};
} // namespace Client::GameGui
