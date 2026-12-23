#pragma once

#include "Kernel/WindowLayouts.h"
#include "Chat/ChatViews.h"
#include "Core/Expected.h"
#include "GameApi.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FrontEndFields.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The chat's season1 documents (interface step 6, family 5): chat.rml (stage 17, the log), bound to the model
// "chatLog", and chat-entrada.rml (stage 22, the input), bound to "chatInput"; each holds its half of a
// Chat::ChatViews. The documents take no input: the game keeps every press, and reads the log's boxes and the two
// EDITs' rectangles back from their zones (Place).
namespace Client::GameGui
{
inline constexpr std::string_view ChatLogModelName = "chatLog";
inline constexpr std::string_view ChatInputModelName = "chatInput";
// The documents, one for each Chat::ChatLayer in its order.
inline constexpr std::array<std::string_view, 1> ChatLogDocuments{"chat"};
inline constexpr std::array<std::string_view, 1> ChatInputDocuments{"chat-entrada"};

// What contracts.md says of the two models besides their fields and zones.
inline constexpr std::string_view ChatLogContractNotes =
    "A row's `nameKind` and `textKind` are `susurro`, `sistema`, `error`, `charla`, `grupo`, `gremio`, `aviso-gremio` "
    "or `heredado` (the row's `inheritedText` and `inheritedBackground` are its colours, 0xAABBGGRR in hex digits). "
    "`upArrow` and `downArrow` are `normal`, `encima` or `apretado`; `thumb` is those or `arrastrado`; `button0` to "
    "`button2` are `normal`, `encima`, `apretado` or `apagado` (the first, with F2 off). `framed` is the log in its "
    "window. The zones are what the game clicks and highlights: `upArrow`, `downArrow`, `track` (its left), `topEdge`, "
    "`resize` (the rectangle that counts as over the log), `buttonsArea` (where the buttons appear) and `button` "
    "(index "
    "0 to 2); a piece moved from season1's place is clicked over its whole box. A button moved out of the strip they "
    "leave from (above y 416) needs `buttonsArea` to reach it: there they leave unless the mouse is in that area or on "
    "one of them. `chatLog` only names the frame's box: the game clicks nothing by it.";
inline constexpr std::string_view ChatInputContractNotes =
    "`messageText`... and `whisperText`... are `mu-edit`'s attributes of the two fields, and `messageField` and "
    "`whisperField` the rectangles the game gives them. `names` lists the other places' whisper names that are not "
    "empty, each with its `top`.";

// What the documents show of a side of the frame, a row and a whisper name: the fields as they read them.
struct ChatSideFields
{
    int index = 0;

    friend bool operator==(const ChatSideFields&, const ChatSideFields&) = default;
};

struct ChatRowFields
{
    int top = 0;
    std::string name;
    std::string text;
    int nameWidth = 0;
    std::string nameKind;
    std::string textKind;
    std::string inheritedText;
    std::string inheritedBackground;
    bool blinking = false;

    friend bool operator==(const ChatRowFields&, const ChatRowFields&) = default;
};

struct ChatLogFields
{
    int x = 0;
    int frameY = 0;
    bool framed = false;
    int width = 0;
    int height = 0;
    int sides = 0;
    std::vector<ChatSideFields> sideRows;
    float backgroundAlpha = 0.0f;
    std::string upArrow;
    std::string downArrow;
    std::string thumb;
    float barTop = 0.0f;
    float thumbY = 0.0f;
    float thumbWidth = 0.0f;
    float thumbHeight = 0.0f;
    float trackHeight = 0.0f;
    bool allFit = false;
    bool gripPressed = false;
    std::string filterTitle;
    std::vector<ChatRowFields> rows;
    float buttonsAlpha = 0.0f;
    bool buttonsShown = false;
    std::array<std::string, 3> buttons;
    bool helpShown = false;
    int help = 0;
    std::string helpText;
};

struct ChatNameFields
{
    int top = 0;
    std::string name;

    friend bool operator==(const ChatNameFields&, const ChatNameFields&) = default;
};

struct ChatInputFields
{
    bool boxShown = false;
    bool fieldsShown = false;
    EditFields message;
    EditFields whisper;
    // The places with a name.
    std::vector<ChatNameFields> names;
    bool whisperMode = false;
};

// The model "chatLog": each field of a Chat::ChatLogView under its name (buttons[i] is button<i>, help is helpShown and
// help). The frame's sides and the rows are lists of records (side.index; row.top, row.name...). Its zones are the
// boxes the log's step asks about (contracts.md).
class GAME_API ChatLogModel
{
public:
    ChatLogModel();
    // The model keeps pointers to its own variables.
    ChatLogModel(const ChatLogModel&) = delete;
    ChatLogModel& operator=(const ChatLogModel&) = delete;
    ChatLogModel(ChatLogModel&&) = delete;
    ChatLogModel& operator=(ChatLogModel&&) = delete;
    ~ChatLogModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The fields from `view`, each that differs from what the document shows marked Changed.
    void Fill(const Chat::ChatLogView& view);

private:
    Gui::GuiModel m_model{std::string(ChatLogModelName)};
    // What the document shows.
    ChatLogFields m_shown;
    std::vector<Gui::GuiRecord> m_sides;
    std::vector<Gui::GuiRecord> m_rows;
};

// The model "chatInput": each field of a Chat::ChatInputView under its name (message.text is messageText), the places'
// names a list of records (name.top, name.name).
class GAME_API ChatInputModel
{
public:
    ChatInputModel();
    ChatInputModel(const ChatInputModel&) = delete;
    ChatInputModel& operator=(const ChatInputModel&) = delete;
    ChatInputModel(ChatInputModel&&) = delete;
    ChatInputModel& operator=(ChatInputModel&&) = delete;
    ~ChatInputModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    void Fill(const Chat::ChatInputView& view);

private:
    Gui::GuiModel m_model{std::string(ChatInputModelName)};
    ChatInputFields m_shown;
    std::vector<Gui::GuiRecord> m_names;
};

class GAME_API ChatWindows
{
public:
    // The skin's two chat documents (season1's where it lacks one) bound to their models. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<ChatWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~ChatWindows();
    ChatWindows(const ChatWindows&) = delete;
    ChatWindows& operator=(const ChatWindows&) = delete;
    ChatWindows(ChatWindows&&) = delete;
    ChatWindows& operator=(ChatWindows&&) = delete;

    // The layer's fields from `views` laid out on `canvas`, and where its document puts what the game tests: the log's
    // boxes, each from the edge it hangs from (the original's for a zone it lacks), or the two EDITs' rectangles. The
    // other layer's half of the place is the original's. None for the input without both of its zones.
    [[nodiscard]] std::optional<Chat::ChatPlace> Place(const Chat::ChatViews& views, Chat::ChatLayer layer,
                                                       const Render::CanvasTransform& canvas);
    // The layer's fields from `views` (Changed for what differs), its document laid out on `canvas` and updated: its
    // zones answer from now on.
    void Show(Chat::ChatLayer layer, const Chat::ChatViews& views, const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Chat::ChatLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);
    // The zone of the layer's document as last shown (`index` for a button), in the pixels of its canvas; none for one
    // it lacks or hides.
    [[nodiscard]] std::optional<Gui::GuiBox> ZoneBox(Chat::ChatLayer layer, std::string_view zone,
                                                     int index = -1) const;

private:
    ChatWindows();

    void PlaceTheLog(const Chat::ChatLogView& view, Kernel::ChatLogLayout& layout) const;

    // Before the layers, which read them.
    ChatLogModel m_logModel;
    ChatInputModel m_inputModel;
    std::unique_ptr<DocumentLayers> m_log;
    std::unique_ptr<DocumentLayers> m_input;
};
} // namespace Client::GameGui
