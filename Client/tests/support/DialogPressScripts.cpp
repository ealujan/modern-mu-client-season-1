#include "Core/PixelSize.h"
#include "support/DialogPresses.h"
#include "support/DialogPressScripts.h"

#include <string_view>
#include <vector>

namespace Client::Tests
{
std::string_view PressGroupFile(PressGroup group)
{
    switch (group)
    {
    case PressGroup::MenuAndNotices:
        return "presses-menu-avisos.txt";
    case PressGroup::Boxes:
        return "presses-cajas.txt";
    case PressGroup::Questions:
        return "presses-preguntas.txt";
    case PressGroup::Mix:
        return "presses-mezcla.txt";
    case PressGroup::PanelsAndMove:
        return "presses-paneles-mover.txt";
    }
    return {};
}

std::string_view PressGroupHeader(PressGroup group)
{
    switch (group)
    {
    case PressGroup::MenuAndNotices:
        return "dialogs Task 2, the Esc menu and the notices: each case opens a dialog in a game scene and presses it "
               "once\n"
               "(support/DialogPress*.cpp). A line is a frame: the state after the step, the rand() after the draw "
               "with\n"
               "the texts it drew, the packets the GameServer got and the dialogs' probe, at 1024 x 768 and\n"
               "1920 x 1080. Recorded with the Client/src of claude/lanes-meet (the ported dialogs). The lines with "
               "the\n"
               "options panel open (options=1) and the three after it closes are recorded again with the panel\n"
               "holding the game as dialog 0x93 did: the mouse is the UI's, the world takes no press, and the\n"
               "rand() goes on from there.";
    case PressGroup::Boxes:
        return "dialogs Task 2, the boxes (0x8a to 0x8d and the event boxes): each case opens a dialog in a game scene "
               "and presses it once\n"
               "(support/DialogPress*.cpp). A line is a frame: the state after the step, the rand() after the draw "
               "with\n"
               "the texts it drew, the packets the GameServer got and the dialogs' probe, at 1024 x 768 and\n"
               "1920 x 1080. Recorded with the Client/src of claude/lanes-meet (the ported dialogs).";
    case PressGroup::Questions:
        return "dialogs Task 2, the questions (the warnings, the shop and the confirm box): each case opens a dialog "
               "in a game scene and presses it once\n"
               "(support/DialogPress*.cpp). A line is a frame: the state after the step, the rand() after the draw "
               "with\n"
               "the texts it drew, the packets the GameServer got and the dialogs' probe, at 1024 x 768 and\n"
               "1920 x 1080. Recorded with the Client/src of claude/lanes-meet (the ported dialogs).";
    case PressGroup::Mix:
        return "dialogs Task 2, the chaos box mode and the jewel mix: each case opens a dialog in a game scene and "
               "presses it once\n"
               "(support/DialogPress*.cpp). A line is a frame: the state after the step, the rand() after the draw "
               "with\n"
               "the texts it drew, the packets the GameServer got and the dialogs' probe, at 1024 x 768 and\n"
               "1920 x 1080. Recorded with the Client/src of claude/lanes-meet (the ported dialogs).";
    case PressGroup::PanelsAndMove:
        return "dialogs Task 2, the panels' dialog and the /move window: each case opens a dialog in a game scene and "
               "presses it once\n"
               "(support/DialogPress*.cpp). A line is a frame: the state after the step, the rand() after the draw "
               "with\n"
               "the texts it drew, the packets the GameServer got and the dialogs' probe, at 1024 x 768 and\n"
               "1920 x 1080. Recorded with the Client/src of claude/lanes-meet (the ported dialogs).";
    }
    return {};
}

std::vector<PressCase> PressCasesOf(PressGroup group, Core::PixelSize screen)
{
    switch (group)
    {
    case PressGroup::MenuAndNotices:
        return MenuAndNoticeCases(screen);
    case PressGroup::Boxes:
        return BoxCases(screen);
    case PressGroup::Questions:
        return QuestionCases(screen);
    case PressGroup::Mix:
        return MixCases(screen);
    case PressGroup::PanelsAndMove:
        return PanelAndMoveCases(screen);
    }
    return {};
}
} // namespace Client::Tests
