#pragma once

#include "Chat/ChatViews.h"
#include "GameApi.h"
#include "Tables/TextTable.h"
#include "Kernel/WindowLayouts.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatLog.h"

#include <cstdint>

namespace Client::Render
{
class SpriteBatch;
}

namespace Client::Render::Text
{
class ITextMeasure;
} // namespace Client::Render::Text

namespace Client::Kernel
{
class StepTime;
} // namespace Client::Kernel

// The chat log's fill (CL8 milestone 3; 06 § El chat): 0x479080, its vtable + 0x14, which the HUD calls in the
// game (0x5a7320, step 17). The original builds the frame with the bar (0x45c460, only with the log in its window), the
// lines (0x45cbb0) and the buttons (0x45d420), all in 640 × 480.
namespace Client::Chat
{
// What the draw uses and leaves: the batch, the texts, the DC's font (0x57634f4) and the colors of 0x465950.
struct ChatLogDrawContext
{
    Render::SpriteBatch& sprites;
    const Render::Text::ITextMeasure& measure;
    Render::Text::FontKind& dcFont;
    // 0x6c8e5c and 0x6c8e64.
    Render::Text::TextColors& textColors;
    // The world's time base, for the blink's count of drawn frames (ADR 0030); without it, the original's.
    const Kernel::StepTime* time = nullptr;
};

struct ChatLogDrawView
{
    // 0x7d3682c and 0x7d36828: the mouse in 640 × 480.
    std::int32_t mouseX = 0;
    std::int32_t mouseY = 0;
    // 0x7d36874: the left button down.
    bool leftDown = false;
    // 0x6c8e68: the chat field open.
    bool chatOpen = false;
    // 0x723c05: with 3 or 4, the lines go down 0x75.
    std::uint8_t crywolfStage = 0;
    // Text.bmd, for the filter's title (754) and the buttons' helps (750, 751 and 752).
    const Tables::TextTable* texts = nullptr;
    // Where the log's document put its boxes on its last draw (HudState::chatLogLayout): the highlight under the mouse
    // and the buttons' help are found there.
    Kernel::ChatLogLayout layout{};
};

// 0x479080: the frame (and the bar, 0x47a230), from the first visible one up to `rows` lines or the end, and the
// buttons, as a view. It writes in `frame` the height, the bar, the blink, the buttons' transparency and, in Crywolf
// with the list at x = 0xba, the y (0x12f), and in the context the DC's font and the colors the original leaves. It
// draws nothing.
[[nodiscard]] GAME_API ChatLogView FillTheChatLog(const Ui::ChatLogState& log, Ui::ChatLogFrame& frame,
                                                  Ui::ChatModes modes, const ChatLogDrawContext& context,
                                                  const ChatLogDrawView& view);

// What the ported drawing left of the batch after the log and after the input, for the ported piece that follows their
// documents: the colour, the blend, the alpha test and the texture switch. Called before the document is drawn.
GAME_API void LeaveTheLogBatch(const ChatLogView& view, Render::SpriteBatch& sprites);
GAME_API void LeaveTheInputBatch(const ChatInputView& view, Render::SpriteBatch& sprites);
} // namespace Client::Chat
