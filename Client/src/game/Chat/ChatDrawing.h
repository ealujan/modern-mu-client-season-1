#pragma once

#include "Chat/ChatViews.h"
#include "GameApi.h"
#include "Render/PackedColor.h"
#include "Render/Text/TextStyle.h"
#include "Ui/ChatInput.h"

#include <cstdint>
#include <optional>

namespace Client::Render
{
class SpriteBatch;
}

namespace Client::Render::Frame
{
class ITextDrawer;
}

// The ported drawing of the chat's views (interface step 6, family 5): today's quads and texts, with the colours and
// the blends the original leaves, for the tests and for a frame whose scene has no documents for the chat. The season1
// documents are checked against it until they draw the chat themselves.
namespace Client::Chat
{
// 0x5aaa77 and 0x5aaa7f: the colours the input leaves for the whisper names.
inline constexpr Render::Text::TextColors WhisperNamesColors{.text = Render::PackedColor{0xffc8c8c8u},
                                                             .background = Render::PackedColor{0x64000000u}};

// What the log's type paints, or none for the types 0x45cbb0 has no case for (7 or more, and the text of the 6, which
// keeps what it finds). `name` is the name's, whose normal chat is darker than its text.
[[nodiscard]] GAME_API std::optional<Render::Text::TextColors> ChatTypeColors(std::int32_t type, bool name);

// 0x479080: the frame, the lines and the buttons of `view`.
GAME_API void DrawTheChatLogView(const ChatLogView& view, Render::SpriteBatch& sprites,
                                 Render::Frame::ITextDrawer& text);

// 0x5aa9a0: the box, the two EDITs (`input` holds them and the focus), the whisper names and the F3 indicator.
GAME_API void DrawTheChatInputView(const ChatInputView& view, const Ui::ChatInputState& input,
                                   Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Chat
