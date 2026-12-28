#pragma once

#include "Render/CanvasTransform.h"
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The message area and the centred notices as plain data (interface step 6, family 5): what 0x5554e0 and 0x554810 read
// of the game, in their order and with their writes, for the messages' documents to show. Texts in UTF-8, as the game
// composes them (Core::DecodeWindows1252 of the bytes); a colour is a kind, not a value.
namespace Client::Ui
{
// The kinds of the area's rows, by their type (0x5554e0): 0 to 5.
inline constexpr std::array<const char*, 6> MessageKinds{"susurro", "sistema", "error", "charla", "grupo", "gremio"};
// A row of any other type (6) takes the colours it finds: they come as data in the line.
inline constexpr const char* InheritedMessageKind = "heredado";
// The kinds of the notices: the highlighted one, and the two halves of the blink.
inline constexpr const char* HighlightedNotice = "resaltado";
inline constexpr const char* LitNotice = "encendido";
inline constexpr const char* DimNotice = "apagado";

// One drawn row of the area (0x5554e0).
struct MessageLine
{
    // After Crywolf.
    std::int32_t top = 0;
    // "name: text" as the original composes it, UTF-8.
    std::string text;
    std::string kind;
    // The mouse's swap of text and background.
    bool swapped = false;
    // With the `heredado` kind, the colours before the swap, 0xAABBGGRR.
    std::uint32_t inheritedText = 0;
    std::uint32_t inheritedBackground = 0;

    friend bool operator==(const MessageLine&, const MessageLine&) = default;
};

// One drawn notice (0x554810), centred on 320.
struct NoticeLine
{
    std::int32_t top = 0;
    std::string text;
    std::string kind;

    friend bool operator==(const NoticeLine&, const NoticeLine&) = default;
};

struct MessagesView
{
    // The notices with a text, bold.
    std::vector<NoticeLine> notices;
    // The front end, or the game with the log in its window.
    bool areaShown = false;
    std::vector<MessageLine> area;
};

// avisos-centro.rml and mensajes.rml.
enum class MessageLayer : std::uint8_t
{
    Notices,
    Area,
};

// What the scenes' draw asks of the messages' documents, which Chat cannot name (game/Gui is above it). Empty, nothing
// is drawn.
struct MessagePorts
{
    // `canvas`: where the layer lies (ADR 0031).
    std::function<void(MessageLayer layer, const MessagesView& view, const Render::CanvasTransform& canvas)> show;
};
} // namespace Client::Ui
