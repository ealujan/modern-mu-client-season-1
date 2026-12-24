#pragma once

#include "Kernel/WindowLayouts.h"
#include "Ui/EditView.h"
#include "Ui/Widget.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// The chat log and the chat input as plain data (interface step 6, family 5): what the HUD's stages 17 and 22 read of
// the game, in their order and with their writes, for the chat's documents to show. Texts in UTF-8, as the game
// composes them (Core::DecodeWindows1252 of the bytes of the packets); a colour is a kind, not a value.
namespace Client::Chat
{
// The kinds of the log's texts, by the type of the line (0x45cbb0): 0 to 6.
inline constexpr std::array<const char*, 7> ChatTypeKinds{"susurro", "sistema", "error",       "charla",
                                                          "grupo",   "gremio",  "aviso-gremio"};
// A text that takes the colours it finds (the type 6's text, and any type the original has no case for): they come as
// data in the row.
inline constexpr const char* InheritedKind = "heredado";

// One drawn row of the log (0x45cbb0).
struct ChatLogRow
{
    // After the age and Crywolf.
    std::int32_t top = 0;
    // NameOf + ": ", UTF-8; empty without a name.
    std::string name;
    // UTF-8.
    std::string text;
    // DesignX of the name's measure: the text starts at x + 10 + nameWidth.
    std::int32_t nameWidth = 0;
    std::string nameKind, textKind;
    // With the `heredado` kind, the colours that the text takes, as 0xAABBGGRR (after the blink's swap).
    std::uint32_t inheritedText = 0;
    std::uint32_t inheritedBackground = 0;
    // The selected name's swap of text and background.
    bool blinking = false;

    friend bool operator==(const ChatLogRow&, const ChatLogRow&) = default;
};

// 0x479080 and what it calls (0x45c460, 0x45cbb0 and 0x45d420).
struct ChatLogView
{
    // The corner after this draw's writes (Crywolf's 0x12f).
    std::int32_t x = 0;
    std::int32_t y = 0;
    // The corner's y when the frame and the filter's title were drawn, before the rows' Crywolf write.
    std::int32_t frameY = 0;
    // Placement 1: the frame, the arrows and the bar; the black backgrounds are cleared.
    bool framed = false;
    std::int32_t width = 0;
    std::int32_t height = 0;
    std::int32_t sides = 0;
    // 1 - log.alpha, exact.
    float backgroundAlpha = 0.0f;
    // `normal`, `encima`, `apretado` and `arrastrado`.
    std::string upArrow, downArrow, thumb;
    // The bar this draw computed, exact.
    float barTop = 0.0f;
    float barBottom = 0.0f;
    float thumbY = 0.0f;
    float thumbWidth = 0.0f;
    float thumbHeight = 0.0f;
    // Everything fits: fewer rows are visible than the log's `rows`. The step runs no track click and the thumb fills
    // the track.
    bool allFit = false;
    bool gripPressed = false;
    // "754: words", empty without a filter.
    std::string filterTitle;
    std::vector<ChatLogRow> rows;
    // After this draw's 0.2.
    float buttonsAlpha = 0.0f;
    // Alpha above 0 and the chat field closed.
    bool buttonsShown = false;
    // `normal`, `encima`, `apretado` and `apagado` (F2 off).
    std::array<std::string, 3> buttons;
    // The button whose help shows.
    std::optional<std::size_t> help;
    std::string helpText;
};

// 0x5aa9a0.
struct ChatInputView
{
    // The chat open or another input.
    bool boxShown = false;
    bool fieldsShown = false;
    // ViewOfTheEdit's, in its order.
    Ui::EditView message, whisper;
    // The top and the name (UTF-8) of each other place's, the empty ones too.
    std::vector<std::pair<std::int32_t, std::string>> whisperNames;
    bool whisperMode = false;
};

struct ChatViews
{
    ChatLogView log;
    ChatInputView input;
};

// chat.rml and chat-entrada.rml.
enum class ChatLayer : std::uint8_t
{
    Log,
    Input,
};

// Where the documents put what the game tests: the log's boxes and the input's two EDITs, in the reference units of
// their canvas.
struct ChatPlace
{
    Kernel::ChatLogLayout log;
    Ui::Rect message, whisper;
};

// What the HUD asks of the chat's documents, which it cannot name (game/Gui is above it). Empty, the layout is the
// original's and nothing is drawn.
struct ChatPorts
{
    std::function<std::optional<ChatPlace>(const ChatViews& views, ChatLayer layer)> place;
    std::function<void(ChatLayer layer, const ChatViews& views)> show;
};
} // namespace Client::Chat
