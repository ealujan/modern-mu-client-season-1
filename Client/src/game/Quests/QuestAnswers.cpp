#include "Quests/QuestAnswers.h"

#include "Kernel/WindowLayouts.h"
#include "Quests/QuestState.h"
#include "Ui/GameDialogs.h"
#include "Ui/Widget.h"

#include <cstdint>
#include <optional>

namespace Client::Quests
{
namespace
{
constexpr std::int32_t LinesTop = 0x42;
constexpr std::int32_t AnswersTopWithoutTheQuest = 0xfa;
} // namespace

const Kernel::LayoutBox& QuestWindowBox(const QuestState& quest)
{
    return quest.x == quest.layout.beside.left ? quest.layout.beside : quest.layout.alone;
}

std::int32_t QuestAnswersTop(const QuestState& quest, const Ui::DialogBoxState& box, bool dialogOpen)
{
    if (quest.currentState != QuestInProgress && dialogOpen)
        return AnswersTopWithoutTheQuest;
    const std::int32_t emptyRows = static_cast<std::int32_t>(Ui::DialogRowCount) - (box.answerCount + box.lineCount);
    return (emptyRows * Ui::DialogLineStep) / 2 + box.lineCount * Ui::DialogLineStep + LinesTop;
}

std::optional<std::int32_t> QuestAnswerUnderTheMouse(const QuestState& quest, const Ui::DialogBoxState& box,
                                                     std::int32_t top, Ui::Point mouse)
{
    const std::int32_t x = mouse.x - quest.x;
    const std::int32_t y = mouse.y - quest.y - top;
    if (x < 0 || x >= QuestWindowBox(quest).width || y < 0 || y >= box.answerCount * Ui::DialogLineStep)
        return std::nullopt;
    return y / Ui::DialogLineStep;
}
} // namespace Client::Quests
