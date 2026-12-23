#pragma once

#include "GameApi.h"
#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Ui/MessageViews.h"

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// The messages' season1 documents (interface step 6, family 5): avisos-centro.rml (the centred notices, 0x554810) and
// mensajes.rml (the old message area, 0x5554e0), both bound to the model "messages", which holds a Ui::MessagesView.
// The documents take no input and have no zones: the game places the rows and the step's right click reads the widths
// the fill measured.
namespace Client::GameGui
{
inline constexpr std::string_view MessagesModelName = "messages";
// The documents, one for each Ui::MessageLayer in its order.
inline constexpr std::array<std::string_view, 2> MessageDocuments{"avisos-centro", "mensajes"};

// What contracts.md says of the model besides its fields.
inline constexpr std::string_view MessagesContractNotes =
    "`notices` are the centred notices with a text, each at its `top` and centred on 320; a `kind` is `resaltado`, "
    "`encendido` or `apagado`. `area` are the old message area's rows, shown when `areaShown`: a `kind` is `susurro`, "
    "`sistema`, `error`, `charla`, `grupo`, `gremio` or `heredado` (the row's `inheritedText` and "
    "`inheritedBackground` are its colours, 0xAABBGGRR in hex digits), and `swapped` swaps the text's colour and the "
    "background's.";

// What the documents show of a notice and of a row of the area: the fields as they read them.
struct CentredNoticeFields
{
    int top = 0;
    std::string text;
    std::string kind;

    friend bool operator==(const CentredNoticeFields&, const CentredNoticeFields&) = default;
};

struct MessageLineFields
{
    int top = 0;
    std::string text;
    std::string kind;
    bool swapped = false;
    std::string inheritedText;
    std::string inheritedBackground;

    friend bool operator==(const MessageLineFields&, const MessageLineFields&) = default;
};

struct MessagesFields
{
    std::vector<CentredNoticeFields> notices;
    bool areaShown = false;
    std::vector<MessageLineFields> area;
};

// The model "messages": each field of a Ui::MessagesView under its name, the notices and the rows lists of records
// (notice.top, notice.text...; line.top, line.text...).
class GAME_API MessagesModel
{
public:
    MessagesModel();
    // The model keeps pointers to its own variables.
    MessagesModel(const MessagesModel&) = delete;
    MessagesModel& operator=(const MessagesModel&) = delete;
    MessagesModel(MessagesModel&&) = delete;
    MessagesModel& operator=(MessagesModel&&) = delete;
    ~MessagesModel() = default;

    [[nodiscard]] Gui::GuiModel& Model();
    // The layer's fields from `view` (`notices`, or `areaShown` and `area`), each that differs from what the documents
    // show marked Changed.
    void Fill(Ui::MessageLayer layer, const Ui::MessagesView& view);

private:
    Gui::GuiModel m_model{std::string(MessagesModelName)};
    // What the documents show.
    MessagesFields m_shown;
    std::vector<Gui::GuiRecord> m_notices;
    std::vector<Gui::GuiRecord> m_area;
};

class GAME_API MessageWindows
{
public:
    // The skin's two message documents (season1's where it lacks one) bound to their model. `host` outlives them.
    [[nodiscard]] static Core::Expected<std::unique_ptr<MessageWindows>, std::string> Open(Gui::GuiHost& host);
    // Closes them.
    ~MessageWindows();
    MessageWindows(const MessageWindows&) = delete;
    MessageWindows& operator=(const MessageWindows&) = delete;
    MessageWindows(MessageWindows&&) = delete;
    MessageWindows& operator=(MessageWindows&&) = delete;

    // The layer's fields from `view` (Changed for what differs), its document laid out on `canvas` and updated.
    void Show(Ui::MessageLayer layer, const Ui::MessagesView& view, const Render::CanvasTransform& canvas);
    // The layer's document, as last shown, into `list`.
    void Draw(Ui::MessageLayer layer, const Render::CanvasTransform& canvas, Render::GuiDrawList& list);

private:
    MessageWindows();

    // Before the layers, which read it.
    MessagesModel m_model;
    // Each document in layers of its own, in MessageDocuments' order: they lie on two canvases, and layers that share
    // them move every document to the one being shown, which lays it out again.
    std::array<std::unique_ptr<DocumentLayers>, MessageDocuments.size()> m_layers;
};
} // namespace Client::GameGui
