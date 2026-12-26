#pragma once

#include "Core/Expected.h"
#include "FrontEnd/LoginViews.h"
#include "GameApi.h"
#include "Gui/CursorWindow.h"
#include "Gui/FrontEndWindow.h"
#include "Gui/GuiHost.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"

#include <memory>
#include <string>

// The login's season1 documents (front end Task 4): one document and one model for each window, drawn at its own turn
// in NewUi::DrawOrder. The documents take no input: the windows keep their steps, their buttons and their text fields,
// and read their places back from the documents' zones. The windows' documents are written in the pixels of their
// canvas's area (Gui::GuiUnits::AreaPixels); the bottom texts, in the 640 x 480 reference.
namespace Client::GameGui
{
struct GAME_API LoginWindows
{
    // All open or none: the first that does not open is the error, and the ones opened before it close. `host`
    // outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<LoginWindows>, std::string> Open(Gui::GuiHost& host);

    std::unique_ptr<FrontEndWindow<FrontEnd::LoginView>> login;        // entrada, "login"
    std::unique_ptr<FrontEndWindow<FrontEnd::ServerListView>> servers; // servidores, "servers"
    std::unique_ptr<FrontEndWindow<Ui::MenuBarView>> bar;              // barra-entrada, "loginBar"
    std::unique_ptr<FrontEndWindow<FrontEnd::CreditsView>> credits;    // creditos, "credits"
    std::unique_ptr<FrontEndWindow<FrontEnd::EscapeView>> menu;        // menu, "menu"
    std::unique_ptr<FrontEndWindow<Ui::NoticeView>> notice;            // aviso, "notice"
    std::unique_ptr<FrontEndWindow<FrontEnd::LoginTextsView>> texts;   // entrada-textos, "loginTexts"
    std::unique_ptr<CursorWindow> cursor;                              // cursor, "cursor"
};
} // namespace Client::GameGui
