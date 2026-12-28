#include "Gui/OldWindowDocuments.h"

#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiBox.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/OldChatFields.h"
#include "Gui/OldFriendsFields.h"
#include "Gui/OldLetterFields.h"
#include "Gui/OldWindowFields.h"
#include "Gui/ViewFields.h"
#include "Gui/ZoneBoxes.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"
#include "Ui/OldWindowViews.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace Client::GameGui
{
namespace
{
// The palette entries whose alpha rule the window list's background (the shadow's) and edges follow (0x491960).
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
    Friends,
    Chat,
    Read,
    Write,
    Portrait,
};
constexpr std::array<Document, 10> AllDocuments{
    Document::Frame,   Document::Box,  Document::AddFriend, Document::WindowList, Document::Icons,
    Document::Friends, Document::Chat, Document::Read,      Document::Write,      Document::Portrait};
constexpr std::string_view HelpZone = "help";
// 0x4a5120: the push button's art takes 1/64 and 1/32 of its size from the texture.
constexpr float PushDu = 0.015625f;
constexpr float PushDv = 0.03125f;
// A chat of the window list: its stripe if it is the chosen one or waits, its friend and, with more than two members,
// the mark at the right.
struct OldChatRowFields
{
    bool stripe = false;
    std::string stripeKind;
    float bandLeft = 0.0f;
    float bandTop = 0.0f;
    float bandWidth = 0.0f;
    float bandHeight = 0.0f;
    OldTextFields text;
    bool marked = false;
    float markLeft = 0.0f;
    float markTop = 0.0f;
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
    // The blink as the original's glColor4ub takes it (ftol of the blink over 255; the background's over 179): the
    // alpha of the kinds `fondo`, `borde` and the stripes, whose colours are the skin's (amigos.rcss).
    float listBackBlink = 0.0f;
    float listBlink = 0.0f;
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

    // 0x4a2620, the friends window.
    OldFriendsFields friends;

    // 0x493fc0, the chat with a friend.
    OldChatFields chat;

    // 0x499d60 and 0x498480, the letters.
    OldReadFields read;
    OldWriteFields write;

    // 0x497c10, the letters' portrait's 2D pieces.
    int portraitLeft = 0;
    int portraitTop = 0;
    int portraitHeight = 0;
    bool portraitBlank = false;
    bool portraitHelp = false;
    bool portraitHelpPressed = false;
};

struct EachChatRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const OldChatRowFields& view, Visit& visit) const
    {
        visit("stripe", shown.stripe, view.stripe);
        visit("stripeKind", shown.stripeKind, view.stripeKind);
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
    OldFriendsLists friends;
    OldChatLists chat;
    OldReadLists read;
    OldWriteLists write;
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
    visit("listBackBlink", shown.listBackBlink, view.listBackBlink);
    visit("listBlink", shown.listBlink, view.listBlink);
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

template <typename Visit> void EachPortraitField(OldFields& shown, const OldFields& view, Visit& visit)
{
    visit("portraitLeft", shown.portraitLeft, view.portraitLeft);
    visit("portraitTop", shown.portraitTop, view.portraitTop);
    visit("portraitHeight", shown.portraitHeight, view.portraitHeight);
    visit("portraitBlank", shown.portraitBlank, view.portraitBlank);
    visit("portraitHelp", shown.portraitHelp, view.portraitHelp);
    visit("portraitHelpPressed", shown.portraitHelpPressed, view.portraitHelpPressed);
}

// The fields of one kind's document but the frame's.
template <typename Visit>
void EachContentField(Document document, OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    if (document == Document::Icons)
        EachIconsField(shown, view, visit);
    else if (document == Document::Box)
        EachBoxField(shown, view, lists, visit);
    else if (document == Document::AddFriend)
        EachAddField(shown, view, lists, visit);
    else if (document == Document::WindowList)
        EachListField(shown, view, lists, visit);
    else if (document == Document::Friends)
        EachFriendsField(shown.friends, view.friends, lists.friends, visit);
    else if (document == Document::Chat)
        EachChatField(shown.chat, view.chat, lists.chat, visit);
    else if (document == Document::Read)
        EachReadField(shown.read, view.read, lists.read, visit);
    else if (document == Document::Write)
        EachWriteField(shown.write, view.write, lists.write, visit);
    else if (document == Document::Portrait)
        EachPortraitField(shown, view, visit);
}

// Every field a document reads: the window's frame, which the bar's icons and the portrait's pieces lack, and its
// kind's own.
template <typename Visit>
void EachField(Document document, OldFields& shown, const OldFields& view, OldLists& lists, Visit& visit)
{
    if (document != Document::Icons && document != Document::Portrait)
        EachFrameField(shown, view, visit);
    EachContentField(document, shown, view, lists, visit);
}

// The blend the content leaves the batch in: the opaque one of a button, otherwise the alpha one, without the alpha
// test once the shadow's untextured rectangle has been drawn.
std::string ModeAfter(const Ui::OldWindowContent& content, bool shadow)
{
    if (Ui::BlendAfterTheContent(content) == Render::BlendMode::Opaque)
        return "opaque";
    // The friends window ends with a checkbox, which goes back to the alpha blend with its test.
    if (std::holds_alternative<Ui::FriendsWindowView>(content))
        return "alpha";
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

// The alpha the original's palette gives a color at `blink` (0x491960: glColor4ub of ftol(blink · 255), the shadow's of
// ftol(blink · 179)). Only the alpha is the game's: the colors are the skin's, by kind.
float BlinkAlpha(std::int32_t index, float blink)
{
    const std::optional<Render::Color> color = Ui::OldWindowPalette(index, blink);
    return color ? color->alpha : 0.0f;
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
    fields.listBackBlink = BlinkAlpha(ListBackIndex, list.blink);
    fields.listBlink = BlinkAlpha(ListEdgeIndex, list.blink);
    for (const Ui::ChatRowInListView& row : list.rows)
    {
        OldChatRowFields shown;
        shown.stripe = !row.kind.empty();
        if (shown.stripe)
            shown.stripeKind = row.kind;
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
    case Ui::OldWindowKind::FriendsWindow:
        return Document::Friends;
    case Ui::OldWindowKind::ChatWindow:
        return Document::Chat;
    case Ui::OldWindowKind::LetterReadWindow:
        return Document::Read;
    case Ui::OldWindowKind::LetterWriteWindow:
        return Document::Write;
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
    else if (const auto* friends = std::get_if<Ui::FriendsWindowView>(&view.content))
        fields.friends = FriendsFieldsOf(*friends);
    else if (const auto* chat = std::get_if<Ui::ChatWindowView>(&view.content))
        fields.chat = ChatFieldsOf(*chat);
    else if (const auto* read = std::get_if<Ui::LetterReadView>(&view.content))
        fields.read = ReadFieldsOf(*read);
    else if (const auto* write = std::get_if<Ui::LetterWriteView>(&view.content))
        fields.write = WriteFieldsOf(*write);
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
    // The documents share one model, so the frame they all read is bound once.
    EachFrameField(m_state->shown, m_state->shown, bind);
    for (const Document document : AllDocuments)
        EachContentField(document, m_state->shown, m_state->shown, m_state->lists, bind);
    m_model.Zone(std::string(HelpZone));
}

OldWindowsModel::~OldWindowsModel() = default;

Gui::GuiModel& OldWindowsModel::Model()
{
    return m_model;
}

void OldWindowsModel::Fill(const Ui::OldWindowView& view)
{
    const Document document = DocumentOf(view.kind);
    FieldFiller fill(m_model);
    EachField(document, m_state->shown, FieldsOf(view), m_state->lists, fill);
}

void OldWindowsModel::FillTheIcons(const Ui::FriendIconsView& view)
{
    FieldFiller fill(m_model);
    EachField(Document::Icons, m_state->shown, FieldsOfTheIcons(view), m_state->lists, fill);
}

void OldWindowsModel::FillThePortrait(const Ui::LetterPortraitView& view)
{
    OldFields fields;
    fields.portraitLeft = view.left;
    fields.portraitTop = view.top;
    fields.portraitHeight = view.height;
    fields.portraitBlank = view.blank;
    fields.portraitHelp = view.help;
    fields.portraitHelpPressed = view.helpPressed;
    FieldFiller fill(m_model);
    EachField(Document::Portrait, m_state->shown, fields, m_state->lists, fill);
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

void OldWindowDocuments::Show(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas)
{
    m_model.Fill(view);
    m_layers->Show(static_cast<std::size_t>(DocumentOf(view.kind)), canvas);
}

void OldWindowDocuments::Draw(Ui::OldWindowKind kind, const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_layers->Draw(static_cast<std::size_t>(DocumentOf(kind)), canvas, list);
}

void OldWindowDocuments::Present(const Ui::OldWindowView& view, const Render::CanvasTransform& canvas,
                                 Render::GuiDrawList& list, Render::SpriteBatch& sprites,
                                 const std::function<void()>& flushSprites, const std::function<void()>& flushGui)
{
    Show(view, canvas);
    Draw(view.kind, canvas, list);
    // c9fa427c: nothing is flushed for a document that drew nothing (the flush changes the draw sequence); the hand-off
    // is the window's whether it drew or not.
    if (!list.Commands().empty())
    {
        flushSprites();
        flushGui();
    }
    Ui::LeaveTheBatchAfterTheWindow(sprites, view);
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

std::optional<Kernel::LayoutBox> OldWindowDocuments::PresentThePortrait(const Ui::LetterPortraitView& view,
                                                                        const Render::CanvasTransform& canvas,
                                                                        Render::GuiDrawList& list,
                                                                        const std::function<void()>& flushSprites,
                                                                        const std::function<void()>& flushGui)
{
    constexpr auto Layer = static_cast<std::size_t>(Document::Portrait);
    m_model.FillThePortrait(view);
    m_layers->Show(Layer, canvas);
    m_layers->Draw(Layer, canvas, list);
    if (!list.Commands().empty())
    {
        flushSprites();
        flushGui();
    }
    const std::optional<Gui::GuiBox> help = m_layers->ZoneBox(Layer, HelpZone);
    if (!help)
        return std::nullopt;
    return LayoutBoxOf(*help, view.left, view.top);
}
} // namespace Client::GameGui
