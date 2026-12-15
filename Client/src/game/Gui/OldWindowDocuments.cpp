#include "Gui/OldWindowDocuments.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/PartyWindows.h"
#include "Gui/ViewFields.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/EditView.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"
#include "Render/SpriteBatch.h"

#include <array>
#include <cstdint>
#include <optional>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
// The palette entries of the window list's background and edges (0x491960).
constexpr std::int32_t ListBackIndex = 3;
constexpr std::int32_t ListEdgeIndex = 15;

// One document per kind of window; the frame-only kinds are marco.rml.
enum class Document : std::size_t
{
    Frame,
    Box,
    AddFriend,
    WindowList,
    Icons,
};
constexpr std::array<Document, 5> AllDocuments{Document::Frame, Document::Box, Document::AddFriend,
                                               Document::WindowList, Document::Icons};
// 0x4a5120: the push button's art takes 1/64 and 1/32 of its size from the texture.
constexpr float PushDu = 0.015625f;
constexpr float PushDv = 0.03125f;

// A text as the game puts it out: where, in which font and with which colors, as a document reads them.
struct OldTextFields
{
    std::string text;
    int left = 0;
    int top = 0;
    std::string font{"normal"};
    std::string color{"ffffffff"};
    std::string background{"00000000"};

    friend bool operator==(const OldTextFields&, const OldTextFields&) = default;
};

// The old button as the template `s1-boton` reads it: its size, its label's place from its corner, its look as words.
struct OldButtonFields
{
    int width = 0;
    int height = 0;
    std::string label;
    int labelLeft = 0;
    int labelTop = 0;
    std::string kind;
    std::string over;
    std::string font{"normal"};

    friend bool operator==(const OldButtonFields&, const OldButtonFields&) = default;
};

// An EDIT as `mu-edit` reads it, with the box the game gave it.
struct OldEditFields
{
    bool shown = false;
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    std::string text;
    bool masked = false;
    bool multiline = false;
    int firstColumn = 0;
    int caretRow = 0;
    int caretColumn = -1;
    int selectionStart = 0;
    int selectionEnd = 0;
    bool blackUnder = false;
    int rowHeight = 0;
    int visibleLines = 0;
    int lineCount = 0;
};

// A chat of the window list: its stripe if it is the chosen one or waits, its friend and, with more than two members,
// the mark at the right.
struct OldChatRowFields
{
    bool stripe = false;
    std::string stripeTint;
    float bandLeft = 0.0f;
    float bandTop = 0.0f;
    float bandWidth = 0.0f;
    float bandHeight = 0.0f;
    OldTextFields text;
    bool marked = false;
    float markLeft = 0.0f;
    float markTop = 0.0f;

    friend bool operator==(const OldChatRowFields&, const OldChatRowFields&) = default;
};

struct OldFields
{
    // 0x492500, the frame of every window.
    int frameLeft = 0;
    int frameTop = 0;
    int frameWidth = 0;
    int frameHeight = 0;
    bool frameShadow = false;
    bool frameBorder = false;
    bool frameTitled = false;
    bool frameResizable = false;
    bool frameDim = false;
    bool frameMinimize = false;
    bool frameStretch = false;
    bool frameStretched = false;
    // The blend the content leaves the batch in, which the title bar and the edges are drawn in.
    std::string frameMode{"alpha"};
    std::string minimizeKind{"normal"};
    std::string stretchKind{"normal"};
    std::string closeKind{"normal"};
    OldTextFields title;

    // 0x4a3a90, the message boxes: two rows and up to two buttons.
    std::vector<OldTextFields> boxLines;
    int boxButtonCount = 0;
    int boxButton0Left = 0;
    int boxButton0Top = 0;
    int boxButton1Left = 0;
    int boxButton1Top = 0;
    std::vector<OldButtonFields> boxButton0;
    std::vector<OldButtonFields> boxButton1;

    // 0x4a3750, the add-a-friend box.
    int addButton0Left = 0;
    int addButton0Top = 0;
    int addButton1Left = 0;
    int addButton1Top = 0;
    std::vector<OldButtonFields> addButton0;
    std::vector<OldButtonFields> addButton1;
    OldEditFields addField;

    // 0x4a5490, the window list: the chats' background and edges, blinking, and the chats' rows.
    bool listShown = false;
    float listLeft = 0.0f;
    float listTop = 0.0f;
    float listWidth = 0.0f;
    float listHeight = 0.0f;
    float listRightEdgeLeft = 0.0f;
    float listBottomEdgeTop = 0.0f;
    std::string listBackTint;
    std::string listEdgeTint;
    std::vector<OldChatRowFields> listRows;

    // 0x4a5120, the bar's friends icons.
    int iconsLeft = 0;
    int iconsTop = 0;
    int iconsWidth = 0;
    int iconsHeight = 0;
    bool iconsFriendsOpen = false;
    bool iconsManLit = false;
    bool iconsLetterShown = false;
    // The push button's art, from the corner to `width / 64` and `height / 32` of the texture.
    std::string iconsPushUv;
};

struct EachTextField
{
    template <typename Text, typename Visit> void operator()(Text& shown, const OldTextFields& view, Visit& visit) const
    {
        visit("text", shown.text, view.text);
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("font", shown.font, view.font);
        visit("color", shown.color, view.color);
        visit("background", shown.background, view.background);
    }
};

struct EachButtonField
{
    template <typename Button, typename Visit>
    void operator()(Button& shown, const OldButtonFields& view, Visit& visit) const
    {
        visit("width", shown.width, view.width);
        visit("height", shown.height, view.height);
        visit("label", shown.label, view.label);
        visit("labelLeft", shown.labelLeft, view.labelLeft);
        visit("labelTop", shown.labelTop, view.labelTop);
        visit("kind", shown.kind, view.kind);
        visit("over", shown.over, view.over);
        visit("font", shown.font, view.font);
    }
};

struct EachChatRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const OldChatRowFields& view, Visit& visit) const
    {
        visit("stripe", shown.stripe, view.stripe);
        visit("stripeTint", shown.stripeTint, view.stripeTint);
        visit("bandLeft", shown.bandLeft, view.bandLeft);
        visit("bandTop", shown.bandTop, view.bandTop);
        visit("bandWidth", shown.bandWidth, view.bandWidth);
        visit("bandHeight", shown.bandHeight, view.bandHeight);
        visit("text", shown.text.text, view.text.text);
        visit("textLeft", shown.text.left, view.text.left);
        visit("textTop", shown.text.top, view.text.top);
        visit("font", shown.text.font, view.text.font);
        visit("color", shown.text.color, view.text.color);
        visit("background", shown.text.background, view.text.background);
        visit("marked", shown.marked, view.marked);
        visit("markLeft", shown.markLeft, view.markLeft);
        visit("markTop", shown.markTop, view.markTop);
    }
};

template <typename Item, typename Each>
FieldList<Item, Each> ListOf(std::vector<Item>& shown, std::vector<Gui::GuiRecord>& records)
{
    return FieldList<Item, Each>{.shown = shown, .records = records, .each = {}};
}

template <typename Visit> void EachTitleField(OldTextFields& shown, const OldTextFields& view, Visit& visit)
{
    visit("titleText", shown.text, view.text);
    visit("titleLeft", shown.left, view.left);
    visit("titleTop", shown.top, view.top);
    visit("titleFont", shown.font, view.font);
    visit("titleColor", shown.color, view.color);
    visit("titleBackground", shown.background, view.background);
}

template <typename Visit> void EachFrameField(OldFields& shown, const OldFields& view, Visit& visit)
{
    visit("frameLeft", shown.frameLeft, view.frameLeft);
    visit("frameTop", shown.frameTop, view.frameTop);
    visit("frameWidth", shown.frameWidth, view.frameWidth);
    visit("frameHeight", shown.frameHeight, view.frameHeight);
    visit("frameShadow", shown.frameShadow, view.frameShadow);
    visit("frameBorder", shown.frameBorder, view.frameBorder);
    visit("frameTitled", shown.frameTitled, view.frameTitled);
    visit("frameResizable", shown.frameResizable, view.frameResizable);
    visit("frameDim", shown.frameDim, view.frameDim);
    visit("frameMinimize", shown.frameMinimize, view.frameMinimize);
    visit("frameStretch", shown.frameStretch, view.frameStretch);
    visit("frameStretched", shown.frameStretched, view.frameStretched);
    visit("frameMode", shown.frameMode, view.frameMode);
    visit("minimizeKind", shown.minimizeKind, view.minimizeKind);
    visit("stretchKind", shown.stretchKind, view.stretchKind);
    visit("closeKind", shown.closeKind, view.closeKind);
    EachTitleField(shown.title, view.title, visit);
}

template <typename Visit>
void EachEditField(std::string_view name, OldEditFields& shown, const OldEditFields& view, Visit& visit)
{
    const auto named = [name](std::string_view field) { return std::format("{}{}", name, field); };
    visit(named("Shown"), shown.shown, view.shown);
    visit(named("Left"), shown.left, view.left);
    visit(named("Top"), shown.top, view.top);
    visit(named("Width"), shown.width, view.width);
    visit(named("Height"), shown.height, view.height);
    visit(named("Text"), shown.text, view.text);
    visit(named("Masked"), shown.masked, view.masked);
    visit(named("Multiline"), shown.multiline, view.multiline);
    visit(named("FirstColumn"), shown.firstColumn, view.firstColumn);
    visit(named("CaretRow"), shown.caretRow, view.caretRow);
    visit(named("CaretColumn"), shown.caretColumn, view.caretColumn);
    visit(named("SelectionStart"), shown.selectionStart, view.selectionStart);
    visit(named("SelectionEnd"), shown.selectionEnd, view.selectionEnd);
    visit(named("BlackUnder"), shown.blackUnder, view.blackUnder);
    visit(named("RowHeight"), shown.rowHeight, view.rowHeight);
    visit(named("VisibleLines"), shown.visibleLines, view.visibleLines);
    visit(named("LineCount"), shown.lineCount, view.lineCount);
}
} // namespace

// The lists of records the documents read.
struct OldLists
{
    std::vector<Gui::GuiRecord> boxLines;
    std::vector<Gui::GuiRecord> boxButton0;
    std::vector<Gui::GuiRecord> boxButton1;
    std::vector<Gui::GuiRecord> addButton0;
    std::vector<Gui::GuiRecord> addButton1;
    std::vector<Gui::GuiRecord> listRows;
};

namespace
{
template <typename Visit> void EachBoxField(OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    visit("boxLines", ListOf<OldTextFields, EachTextField>(shown.boxLines, lists.boxLines), view.boxLines);
    visit("boxButtonCount", shown.boxButtonCount, view.boxButtonCount);
    visit("boxButton0Left", shown.boxButton0Left, view.boxButton0Left);
    visit("boxButton0Top", shown.boxButton0Top, view.boxButton0Top);
    visit("boxButton1Left", shown.boxButton1Left, view.boxButton1Left);
    visit("boxButton1Top", shown.boxButton1Top, view.boxButton1Top);
    visit("boxButton0", ListOf<OldButtonFields, EachButtonField>(shown.boxButton0, lists.boxButton0), view.boxButton0);
    visit("boxButton1", ListOf<OldButtonFields, EachButtonField>(shown.boxButton1, lists.boxButton1), view.boxButton1);
}

template <typename Visit> void EachAddField(OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    visit("addButton0Left", shown.addButton0Left, view.addButton0Left);
    visit("addButton0Top", shown.addButton0Top, view.addButton0Top);
    visit("addButton1Left", shown.addButton1Left, view.addButton1Left);
    visit("addButton1Top", shown.addButton1Top, view.addButton1Top);
    visit("addButton0", ListOf<OldButtonFields, EachButtonField>(shown.addButton0, lists.addButton0), view.addButton0);
    visit("addButton1", ListOf<OldButtonFields, EachButtonField>(shown.addButton1, lists.addButton1), view.addButton1);
    EachEditField("addField", shown.addField, view.addField, visit);
}

template <typename Visit> void EachListField(OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    visit("listShown", shown.listShown, view.listShown);
    visit("listLeft", shown.listLeft, view.listLeft);
    visit("listTop", shown.listTop, view.listTop);
    visit("listWidth", shown.listWidth, view.listWidth);
    visit("listHeight", shown.listHeight, view.listHeight);
    visit("listRightEdgeLeft", shown.listRightEdgeLeft, view.listRightEdgeLeft);
    visit("listBottomEdgeTop", shown.listBottomEdgeTop, view.listBottomEdgeTop);
    visit("listBackTint", shown.listBackTint, view.listBackTint);
    visit("listEdgeTint", shown.listEdgeTint, view.listEdgeTint);
    visit("listRows", ListOf<OldChatRowFields, EachChatRowField>(shown.listRows, lists.listRows), view.listRows);
}

template <typename Visit> void EachIconsField(OldFields& shown, const OldFields& view, Visit& visit)
{
    visit("iconsLeft", shown.iconsLeft, view.iconsLeft);
    visit("iconsTop", shown.iconsTop, view.iconsTop);
    visit("iconsWidth", shown.iconsWidth, view.iconsWidth);
    visit("iconsHeight", shown.iconsHeight, view.iconsHeight);
    visit("iconsFriendsOpen", shown.iconsFriendsOpen, view.iconsFriendsOpen);
    visit("iconsManLit", shown.iconsManLit, view.iconsManLit);
    visit("iconsLetterShown", shown.iconsLetterShown, view.iconsLetterShown);
    visit("iconsPushUv", shown.iconsPushUv, view.iconsPushUv);
}

// Every field of the frame and of the kind's document.
template <typename Visit>
void EachField(Document document, OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    if (document == Document::Icons)
    {
        EachIconsField(shown, view, visit);
        return;
    }
    EachFrameField(shown, view, visit);
    if (document == Document::Box)
        EachBoxField(shown, view, lists, visit);
    else if (document == Document::AddFriend)
        EachAddField(shown, view, lists, visit);
    else if (document == Document::WindowList)
        EachListField(shown, view, lists, visit);
}

// A color as the eight hex digits the documents read: 0xAABBGGRR.
std::string HexOf(Render::PackedColor color)
{
    return std::format("{:08x}", Render::BitsOf(color));
}

OldTextFields TextFieldsOf(const Ui::OldText& text)
{
    return OldTextFields{.text = text.text,
                         .left = text.left,
                         .top = text.top,
                         .font = std::string(FontNameOf(text.font)),
                         .color = HexOf(text.colors.text),
                         .background = HexOf(text.colors.background)};
}

OldButtonFields ButtonFieldsOf(const Ui::OldButtonView& button)
{
    return OldButtonFields{.width = button.width,
                           .height = button.height,
                           .label = button.label,
                           .labelLeft = button.labelLeft - button.left,
                           .labelTop = button.labelTop - button.top,
                           .kind = button.kind,
                           .over = button.mouseOver ? "si" : "no"};
}

OldEditFields EditFieldsOf(const Ui::EditFieldView& field)
{
    OldEditFields fields;
    fields.shown = field.shown;
    if (!field.shown || field.field == nullptr)
        return fields;
    const Ui::EditView& edit = field.edit;
    fields.left = field.field->base.x;
    fields.top = field.field->base.y;
    fields.width = field.field->base.width;
    fields.height = field.field->base.height;
    fields.text = edit.text;
    fields.masked = edit.masked;
    fields.multiline = edit.multiline;
    fields.firstColumn = edit.firstColumn;
    fields.caretRow = edit.caretRow;
    fields.caretColumn = edit.caretColumn;
    fields.selectionStart = edit.selectionStart;
    fields.selectionEnd = edit.selectionEnd;
    fields.blackUnder = edit.blackUnder;
    fields.rowHeight = edit.rowHeight;
    fields.visibleLines = edit.visibleLines;
    fields.lineCount = edit.lineCount;
    return fields;
}

// The blend the content leaves the batch in: the opaque one of a button, otherwise the alpha one, without the alpha
// test once the shadow's untextured rectangle has been drawn.
std::string ModeAfter(const Ui::OldWindowContent& content, bool shadow)
{
    if (Ui::BlendAfterTheContent(content) == Render::BlendMode::Opaque)
        return "opaque";
    return shadow ? "alpha-notest" : "alpha";
}

void FillTheFrame(OldFields& fields, const Ui::OldWindowView& view)
{
    const Ui::OldFrameView& frame = view.frame;
    fields.frameLeft = frame.left;
    fields.frameTop = frame.top;
    fields.frameWidth = frame.width;
    fields.frameHeight = frame.height;
    fields.frameShadow = frame.shadow;
    fields.frameBorder = frame.border;
    fields.frameTitled = frame.titled;
    fields.frameResizable = frame.resizable;
    fields.frameDim = frame.dim;
    fields.frameMinimize = frame.minimizeShown;
    fields.frameStretch = frame.stretchShown;
    fields.frameStretched = frame.stretched;
    fields.frameMode = ModeAfter(view.content, frame.shadow);
    fields.minimizeKind = frame.minimizeKind;
    fields.stretchKind = frame.stretchKind;
    fields.closeKind = frame.closeKind;
    fields.title = TextFieldsOf(frame.title);
}

void FillTheBox(OldFields& fields, const Ui::MessageBoxView& box)
{
    for (const Ui::OldText& line : box.lines)
        if (!line.text.empty())
            fields.boxLines.push_back(TextFieldsOf(line));
    fields.boxButtonCount = box.buttonCount;
    const Ui::OldButtonView& first = box.buttons[0];
    fields.boxButton0Left = first.left;
    fields.boxButton0Top = first.top;
    fields.boxButton0 = {ButtonFieldsOf(first)};
    if (box.buttonCount > 1)
    {
        const Ui::OldButtonView& second = box.buttons[1];
        fields.boxButton1Left = second.left;
        fields.boxButton1Top = second.top;
        fields.boxButton1 = {ButtonFieldsOf(second)};
    }
}

void FillTheAddBox(OldFields& fields, const Ui::AddFriendBoxView& box)
{
    fields.addButton0Left = box.buttons[0].left;
    fields.addButton0Top = box.buttons[0].top;
    fields.addButton0 = {ButtonFieldsOf(box.buttons[0])};
    fields.addButton1Left = box.buttons[1].left;
    fields.addButton1Top = box.buttons[1].top;
    fields.addButton1 = {ButtonFieldsOf(box.buttons[1])};
    fields.addField = EditFieldsOf(box.field);
}

// A palette color as the four floats of a tint: the game's glColor4ub bytes over 255, written so that they read back
// exactly.
std::string TintOf(std::int32_t index, float alpha)
{
    const std::optional<Render::Color> color = Ui::OldWindowPalette(index, alpha);
    if (!color)
        return "0 0 0 0";
    return std::format("{} {} {} {}", color->red, color->green, color->blue, color->alpha);
}

void FillTheWindowList(OldFields& fields, const Ui::WindowListView& list)
{
    fields.listShown = list.chatsShown;
    if (!list.chatsShown)
        return;
    fields.listLeft = list.left;
    fields.listTop = list.top;
    fields.listWidth = list.width;
    fields.listHeight = list.height;
    fields.listRightEdgeLeft = list.rightEdgeLeft;
    fields.listBottomEdgeTop = list.bottomEdgeTop;
    fields.listBackTint = TintOf(ListBackIndex, list.blink);
    fields.listEdgeTint = TintOf(ListEdgeIndex, list.blink);
    for (const Ui::ChatRowInListView& row : list.rows)
    {
        OldChatRowFields shown;
        shown.stripe = !row.kind.empty();
        if (shown.stripe)
            shown.stripeTint = TintOf(row.paletteIndex, list.blink);
        shown.bandLeft = row.bandLeft;
        shown.bandTop = row.bandTop;
        shown.bandWidth = row.bandWidth;
        shown.bandHeight = row.bandHeight;
        shown.text = TextFieldsOf(row.text);
        shown.marked = row.marked;
        shown.markLeft = row.markLeft;
        shown.markTop = row.markTop;
        fields.listRows.push_back(std::move(shown));
    }
}

OldFields FieldsOfTheIcons(const Ui::FriendIconsView& view)
{
    OldFields fields;
    fields.iconsLeft = view.left;
    fields.iconsTop = view.top;
    fields.iconsWidth = view.width;
    fields.iconsHeight = view.height;
    fields.iconsFriendsOpen = view.friendsOpen;
    fields.iconsManLit = view.manLit;
    fields.iconsLetterShown = view.letterShown;
    fields.iconsPushUv =
        std::format("0 0 {} {}", static_cast<float>(view.width) * PushDu, static_cast<float>(view.height) * PushDv);
    return fields;
}

Document DocumentOf(Ui::OldWindowKind kind)
{
    switch (kind)
    {
    case Ui::OldWindowKind::WindowList:
        return Document::WindowList;
    case Ui::OldWindowKind::MessageBox:
        return Document::Box;
    case Ui::OldWindowKind::AddFriendBox:
        return Document::AddFriend;
    default:
        return Document::Frame;
    }
}

OldFields FieldsOf(const Ui::OldWindowView& view)
{
    OldFields fields;
    FillTheFrame(fields, view);
    if (const auto* box = std::get_if<Ui::MessageBoxView>(&view.content))
        FillTheBox(fields, *box);
    else if (const auto* add = std::get_if<Ui::AddFriendBoxView>(&view.content))
        FillTheAddBox(fields, *add);
    else if (const auto* list = std::get_if<Ui::WindowListView>(&view.content))
        FillTheWindowList(fields, *list);
    return fields;
}
} // namespace

struct OldWindowsModel::State
{
    OldFields shown;
    OldLists lists;
};

OldWindowsModel::OldWindowsModel() : m_state(std::make_unique<State>())
{
    FieldBinder bind(m_model);
    for (const Document document : AllDocuments)
        EachField(document, m_state->shown, m_state->shown, m_state->lists, bind);
}

OldWindowsModel::~OldWindowsModel() = default;

Gui::GuiModel& OldWindowsModel::Model()
{
    return m_model;
}

void OldWindowsModel::Fill(const Ui::OldWindowView& view)
{
    FieldFiller fill(m_model);
    EachField(DocumentOf(view.kind), m_state->shown, FieldsOf(view), m_state->lists, fill);
}

void OldWindowsModel::FillTheIcons(const Ui::FriendIconsView& view)
{
    FieldFiller fill(m_model);
    EachField(Document::Icons, m_state->shown, FieldsOfTheIcons(view), m_state->lists, fill);
}

OldWindowDocuments::OldWindowDocuments() = default;

OldWindowDocuments::~OldWindowDocuments() = default;

Core::Expected<std::unique_ptr<OldWindowDocuments>, std::string> OldWindowDocuments::Open(Gui::GuiHost& host)
{
    std::unique_ptr<OldWindowDocuments> documents(new OldWindowDocuments());
    auto layers = DocumentLayers::Open(host, documents->m_model.Model(), OldWindowDocumentNames);
    if (!layers.HasValue())
        return Core::Unexpected(std::move(layers).Error());
    documents->m_layers = std::move(layers).Value();
    return documents;
}

bool OldWindowDocuments::Draws(Ui::OldWindowKind kind)
{
    switch (kind)
    {
    case Ui::OldWindowKind::Frame:
    case Ui::OldWindowKind::FriendTab:
    case Ui::OldWindowKind::WindowsTab:
    case Ui::OldWindowKind::LettersTab:
    case Ui::OldWindowKind::MessageBox:
    case Ui::OldWindowKind::AddFriendBox:
    case Ui::OldWindowKind::WindowList:
        return true;
    default:
        return false;
    }
}

void OldWindowDocuments::Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(DocumentOf(view.kind)), canvas);
}

void OldWindowDocuments::Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(DocumentOf(kind)), canvas, list);
}

void OldWindowDocuments::ShowTheIcons(const Ui::FriendIconsView& view, const Render::CanvasTransform& canvas)
{
    m_model.FillTheIcons(view);
    m_layers->Show(static_cast<std::size_t>(Document::Icons), canvas);
}

void OldWindowDocuments::DrawTheIcons(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(Document::Icons), canvas, list);
}
} // namespace Client::GameGui
