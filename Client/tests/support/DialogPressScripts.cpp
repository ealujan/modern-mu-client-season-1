#include "Core/PixelSize.h"
#include "Input/Key.h"
#include "support/DialogPresses.h"
#include "support/DialogPressScripts.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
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
        return "dialogs Task 2, the Esc menu and the notices: each case opens a dialog in a game scene, presses it "
               "once\n"
               "(support/DialogPressScripts.cpp) and the frames are the state after the step, the rand() after the "
               "draw\n"
               "with the texts it drew, the packets the GameServer got and the dialogs' probe with a hash of what "
               "they\n"
               "drew, at 1024 x 768 and 1920 x 1080. Recorded with the source at 27f3414b (the ported dialogs).";
    case PressGroup::Boxes:
        return "dialogs Task 2, the boxes (0x8a to 0x8d and the event boxes): each case opens a dialog in a game "
               "scene, presses it once\n"
               "(support/DialogPress*.cpp) and the frames are the state after the step, the rand() after the draw\n"
               "with the texts it drew, the packets the GameServer got and the dialogs' probe with a hash of what "
               "they\n"
               "drew, at 1024 x 768 and 1920 x 1080. Recorded with the source at 27f3414b (the ported dialogs).";
    case PressGroup::Questions:
        return "dialogs Task 2, the questions (the warnings, the shop and the confirm box): each case opens a dialog "
               "in a game scene, presses it once\n"
               "(support/DialogPress*.cpp) and the frames are the state after the step, the rand() after the draw\n"
               "with the texts it drew, the packets the GameServer got and the dialogs' probe with a hash of what "
               "they\n"
               "drew, at 1024 x 768 and 1920 x 1080. Recorded with the source at 27f3414b (the ported dialogs).";
    case PressGroup::Mix:
        return "dialogs Task 2, the chaos box mode and the jewel mix: each case opens a dialog in a game scene, "
               "presses it once\n"
               "(support/DialogPress*.cpp) and the frames are the state after the step, the rand() after the draw\n"
               "with the texts it drew, the packets the GameServer got and the dialogs' probe with a hash of what "
               "they\n"
               "drew, at 1024 x 768 and 1920 x 1080. Recorded with the source at 27f3414b (the ported dialogs).";
    case PressGroup::PanelsAndMove:
        return "dialogs Task 2, the panels' dialog and the /move window: each case opens a dialog in a game scene, "
               "presses it once\n"
               "(support/DialogPress*.cpp) and the frames are the state after the step, the rand() after the draw\n"
               "with the texts it drew, the packets the GameServer got and the dialogs' probe with a hash of what "
               "they\n"
               "drew, at 1024 x 768 and 1920 x 1080. Recorded with the source at 27f3414b (the ported dialogs).";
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
