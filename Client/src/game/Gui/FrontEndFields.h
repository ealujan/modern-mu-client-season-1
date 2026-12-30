#pragma once

#include "FrontEnd/LoadingViews.h"
#include "FrontEnd/LoginViews.h"
#include "GameApi.h"
#include "Gui/GuiModel.h"
#include "Gui/ViewFields.h"
#include "Render/Text/FontSet.h"
#include "Ui/Button.h"
#include "Ui/EditView.h"
#include "Ui/MenuBar.h"
#include "Ui/Notices.h"
#include "Ui/NoticeWindow.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// How the front end's views reach their documents (front end Task 4): each view's fields as the documents read them,
// under the names `Each<View>Field` visits (ViewFields). A member's member is joined in camel case (`ok.state` is
// `okState`), a state, a font and a notice's kind are the Spanish words a skin colours, a color is its eight hex
// digits, and lists are record lists (`item.row`, `item.loadWidth`...). `Fields` of a view is what the document shows;
// `Of` fills it from the view, and `Each` visits it. The password is only the asterisks its view holds.
namespace Client::GameGui
{
// normal, presionado, encima, marcado, marcado-presionado, marcado-encima, desactivado or marcado-desactivado.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::ButtonState state);
// sin-boton, aceptar, aceptar-cancelar or codigo.
[[nodiscard]] GAME_API std::string_view KindOf(Ui::NoticeKind kind);
// normal, bold, bigbold, other12 or credits: the names of mu-text's `font`.
[[nodiscard]] GAME_API std::string_view KindOf(Render::Text::FontKind font);
// cuenta or clave: the field that has the Windows focus.
[[nodiscard]] GAME_API std::string_view KindOf(FrontEnd::LoginFocus focus);

// A button as a document shows it.
struct ButtonFields
{
    int frame = 0;
    std::string state = "normal";
    std::string label;
};

// An EDIT as `mu-edit` draws it: Ui::EditView's fields, the font as its word.
struct EditFields
{
    std::string text;
    bool masked = false;
    bool multiline = false;
    int firstColumn = 0;
    int caretRow = 0;
    int caretColumn = -1;
    int caretPlace = 0;
    int selectionStart = 0;
    int selectionEnd = 0;
    bool blackUnder = false;
    int rowHeight = 0;
    int visibleLines = 0;
    std::string measureFont = "normal";
    int lineCount = 0;
};

[[nodiscard]] GAME_API ButtonFields FieldsOf(const Ui::ButtonView& button);
[[nodiscard]] GAME_API EditFields FieldsOf(const Ui::EditView& edit);

// The names a button's or an EDIT's fields have under `prefix`.
struct GAME_API ButtonNames
{
    explicit ButtonNames(std::string_view prefix);
    std::string frame, state, label;
};

struct GAME_API EditNames
{
    explicit EditNames(std::string_view prefix);
    std::string text, masked, multiline, firstColumn, caretRow, caretColumn, caretPlace, selectionStart, selectionEnd,
        blackUnder, rowHeight, visibleLines, measureFont, lineCount;
};

template <typename Visit>
void EachButtonField(const ButtonNames& names, ButtonFields& shown, const ButtonFields& view, Visit& visit)
{
    visit(names.frame, shown.frame, view.frame);
    visit(names.state, shown.state, view.state);
    visit(names.label, shown.label, view.label);
}

template <typename Visit>
void EachEditField(const EditNames& names, EditFields& shown, const EditFields& view, Visit& visit)
{
    visit(names.text, shown.text, view.text);
    visit(names.masked, shown.masked, view.masked);
    visit(names.multiline, shown.multiline, view.multiline);
    visit(names.firstColumn, shown.firstColumn, view.firstColumn);
    visit(names.caretRow, shown.caretRow, view.caretRow);
    visit(names.caretColumn, shown.caretColumn, view.caretColumn);
    visit(names.caretPlace, shown.caretPlace, view.caretPlace);
    visit(names.selectionStart, shown.selectionStart, view.selectionStart);
    visit(names.selectionEnd, shown.selectionEnd, view.selectionEnd);
    visit(names.blackUnder, shown.blackUnder, view.blackUnder);
    visit(names.rowHeight, shown.rowHeight, view.rowHeight);
    visit(names.visibleLines, shown.visibleLines, view.visibleLines);
    visit(names.measureFont, shown.measureFont, view.measureFont);
    visit(names.lineCount, shown.lineCount, view.lineCount);
}

// The window's documents' traits: the fields a view gives, how to fill them and visit them, and the zones its document
// may name. Specialized by each view.
template <typename View> struct FrontEndFields;

// ---- the login window (entrada): model "login".
struct LoginFields
{
    int left = 0;
    int top = 0;
    EditFields account, password;
    std::string focus = "cuenta";
    ButtonFields ok, cancel;
    std::string accountLabel, passwordLabel, title;
};

template <> struct FrontEndFields<FrontEnd::LoginView>
{
    using Fields = LoginFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::LoginView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        static const ButtonNames ok("ok");
        static const ButtonNames cancel("cancel");
        static const EditNames account("account");
        static const EditNames password("password");
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        EachEditField(account, shown.account, view.account, visit);
        EachEditField(password, shown.password, view.password, visit);
        visit("focus", shown.focus, view.focus);
        EachButtonField(ok, shown.ok, view.ok, visit);
        EachButtonField(cancel, shown.cancel, view.cancel, visit);
        visit("accountLabel", shown.accountLabel, view.accountLabel);
        visit("passwordLabel", shown.passwordLabel, view.passwordLabel);
        visit("title", shown.title, view.title);
    }
};

// ---- the server list (servidores): model "servers".
struct ServerGroupItem
{
    int frame = 0;
    std::string state;
    std::string label;
    int index = 0;  // its place among the buttons: the zone's index
    int column = 0; // 0 and 1, the two columns of ten, and 2, the one centered below
    int row = 0;
};

struct ServerItem
{
    int frame = 0;
    std::string state;
    std::string label;
    int index = 0;
    int row = 0;
    int loadWidth = 0;
    bool nonPvp = false;
    std::string name;
    std::string loadText;
    int load = 0;
};

struct ServerFrameItem
{
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    int u = 0;
    int v = 0;
    int line = 0;
};

struct ServerListFields
{
    int left = 0;
    int top = 0;
    int descriptionHeight = 0;
    int serversTop = 0;
    int loginMiddle = 0;
    int chosen = -1;
    bool chosenFlip = false;
    int mostServers = 0;
    bool descriptionShown = false;
    bool anyDescription = false;
    std::string description0, description1;
    std::vector<ServerGroupItem> groups;
    std::vector<ServerItem> servers;
    std::vector<ServerFrameItem> frame;
    std::string groupTwenty0, groupTwenty1, groupTwenty2;
    std::string groupTwentyColor;
};

template <> struct FrontEndFields<FrontEnd::ServerListView>
{
    using Fields = ServerListFields;
    struct Lists
    {
        std::vector<Gui::GuiRecord> groups, servers, frame;
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::ServerListView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    struct EachGroup
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("frame", shown.frame, view.frame);
            visit("state", shown.state, view.state);
            visit("label", shown.label, view.label);
            visit("index", shown.index, view.index);
            visit("column", shown.column, view.column);
            visit("row", shown.row, view.row);
        }
    };

    struct EachServer
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("frame", shown.frame, view.frame);
            visit("state", shown.state, view.state);
            visit("label", shown.label, view.label);
            visit("index", shown.index, view.index);
            visit("row", shown.row, view.row);
            visit("loadWidth", shown.loadWidth, view.loadWidth);
            visit("nonPvp", shown.nonPvp, view.nonPvp);
            visit("name", shown.name, view.name);
            visit("loadText", shown.loadText, view.loadText);
            visit("load", shown.load, view.load);
        }
    };

    struct EachFrame
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("left", shown.left, view.left);
            visit("top", shown.top, view.top);
            visit("width", shown.width, view.width);
            visit("height", shown.height, view.height);
            visit("u", shown.u, view.u);
            visit("v", shown.v, view.v);
            visit("line", shown.line, view.line);
        }
    };

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& lists, Visit& visit)
    {
        const FieldList<ServerGroupItem, EachGroup> groups{.shown = shown.groups, .records = lists.groups, .each = {}};
        const FieldList<ServerItem, EachServer> servers{.shown = shown.servers, .records = lists.servers, .each = {}};
        const FieldList<ServerFrameItem, EachFrame> frame{.shown = shown.frame, .records = lists.frame, .each = {}};
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("descriptionHeight", shown.descriptionHeight, view.descriptionHeight);
        visit("serversTop", shown.serversTop, view.serversTop);
        visit("loginMiddle", shown.loginMiddle, view.loginMiddle);
        visit("chosen", shown.chosen, view.chosen);
        visit("chosenFlip", shown.chosenFlip, view.chosenFlip);
        visit("mostServers", shown.mostServers, view.mostServers);
        visit("descriptionShown", shown.descriptionShown, view.descriptionShown);
        visit("anyDescription", shown.anyDescription, view.anyDescription);
        visit("description0", shown.description0, view.description0);
        visit("description1", shown.description1, view.description1);
        visit("groups", groups, view.groups);
        visit("servers", servers, view.servers);
        visit("frame", frame, view.frame);
        visit("groupTwenty0", shown.groupTwenty0, view.groupTwenty0);
        visit("groupTwenty1", shown.groupTwenty1, view.groupTwenty1);
        visit("groupTwenty2", shown.groupTwenty2, view.groupTwenty2);
        visit("groupTwentyColor", shown.groupTwentyColor, view.groupTwentyColor);
    }
};

// ---- the login's bar (barra-entrada): model "loginBar".
struct MenuBarFields
{
    int left = 0;
    int top = 0;
    int width = 0;
    ButtonFields menu, credit;
};

template <> struct FrontEndFields<Ui::MenuBarView>
{
    using Fields = MenuBarFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const Ui::MenuBarView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        static const ButtonNames menu("menu");
        static const ButtonNames credit("credit");
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        EachButtonField(menu, shown.menu, view.menu, visit);
        EachButtonField(credit, shown.credit, view.credit, visit);
    }
};

// ---- the credits (creditos): model "credits".
struct CreditsNameItem
{
    int left = 0;
    int width = 0;
    std::string text;
};

struct CreditsFields
{
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    int decoLeft = 0;
    int decoTop = 0;
    int illustration = 0;
    float illustrationOpacity = 0.0f;
    std::string title, role;
    std::vector<CreditsNameItem> names;
    float bar0Opacity = 0.0f;
    float bar1Opacity = 0.0f;
    float bar2Opacity = 0.0f;
    ButtonFields close;
};

template <> struct FrontEndFields<FrontEnd::CreditsView>
{
    using Fields = CreditsFields;
    struct Lists
    {
        std::vector<Gui::GuiRecord> names;
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::CreditsView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    struct EachName
    {
        template <typename Shown, typename View, typename Visit>
        void operator()(Shown& shown, const View& view, Visit& visit) const
        {
            visit("left", shown.left, view.left);
            visit("width", shown.width, view.width);
            visit("text", shown.text, view.text);
        }
    };

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& lists, Visit& visit)
    {
        static const ButtonNames close("close");
        const FieldList<CreditsNameItem, EachName> names{.shown = shown.names, .records = lists.names, .each = {}};
        visit("scaleX", shown.scaleX, view.scaleX);
        visit("scaleY", shown.scaleY, view.scaleY);
        visit("decoLeft", shown.decoLeft, view.decoLeft);
        visit("decoTop", shown.decoTop, view.decoTop);
        visit("illustration", shown.illustration, view.illustration);
        visit("illustrationOpacity", shown.illustrationOpacity, view.illustrationOpacity);
        visit("title", shown.title, view.title);
        visit("role", shown.role, view.role);
        visit("names", names, view.names);
        visit("bar0Opacity", shown.bar0Opacity, view.bar0Opacity);
        visit("bar1Opacity", shown.bar1Opacity, view.bar1Opacity);
        visit("bar2Opacity", shown.bar2Opacity, view.bar2Opacity);
        EachButtonField(close, shown.close, view.close, visit);
    }
};

// ---- the Esc window (menu): model "menu".
struct EscapeFields
{
    int left = 0;
    int top = 0;
    int height = 0;
    std::array<ButtonFields, 4> buttons;
    bool anotherServer = false;
};

template <> struct FrontEndFields<FrontEnd::EscapeView>
{
    using Fields = EscapeFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::EscapeView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        static const std::array<ButtonNames, 4> buttons{ButtonNames("quit"), ButtonNames("server"),
                                                        ButtonNames("options"), ButtonNames("close")};
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("height", shown.height, view.height);
        for (std::size_t index = 0; index < buttons.size(); ++index)
            EachButtonField(buttons[index], shown.buttons[index], view.buttons[index], visit);
        visit("anotherServer", shown.anotherServer, view.anotherServer);
    }
};

// ---- the notice (aviso): model "notice".
struct NoticeFields
{
    int left = 0;
    int top = 0;
    std::string kind = "aceptar";
    int lineCount = 0;
    std::string line0, line1;
    int textNumber = 0;
    std::string code;
    ButtonFields ok, cancel;
};

template <> struct FrontEndFields<Ui::NoticeView>
{
    using Fields = NoticeFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const Ui::NoticeView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        static const ButtonNames ok("ok");
        static const ButtonNames cancel("cancel");
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("kind", shown.kind, view.kind);
        visit("lineCount", shown.lineCount, view.lineCount);
        visit("line0", shown.line0, view.line0);
        visit("line1", shown.line1, view.line1);
        visit("textNumber", shown.textNumber, view.textNumber);
        visit("code", shown.code, view.code);
        EachButtonField(ok, shown.ok, view.ok, visit);
        EachButtonField(cancel, shown.cancel, view.cancel, visit);
    }
};

// ---- the bottom texts (entrada-textos): model "loginTexts".
struct LoginTextsFields
{
    bool leftShown = false;
    bool rightShown = false;
    bool versionShown = false;
    std::string left, right, version;
    int leftX = 0;
    int textsTop = 0;
    int versionTop = 0;
};

template <> struct FrontEndFields<FrontEnd::LoginTextsView>
{
    using Fields = LoginTextsFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::LoginTextsView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("leftShown", shown.leftShown, view.leftShown);
        visit("rightShown", shown.rightShown, view.rightShown);
        visit("versionShown", shown.versionShown, view.versionShown);
        visit("left", shown.left, view.left);
        visit("right", shown.right, view.right);
        visit("version", shown.version, view.version);
        visit("leftX", shown.leftX, view.leftX);
        visit("textsTop", shown.textsTop, view.textsTop);
        visit("versionTop", shown.versionTop, view.versionTop);
    }
};

// ---- the loading screen (cargando): model "loading".
struct LoadingFields
{
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    int barWidth = 0;
};

template <> struct FrontEndFields<FrontEnd::LoadingView>
{
    using Fields = LoadingFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::LoadingView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("scaleX", shown.scaleX, view.scaleX);
        visit("scaleY", shown.scaleY, view.scaleY);
        visit("barWidth", shown.barWidth, view.barWidth);
    }
};

// ---- the world loading screen (cargando-mundo): model "worldLoading".
struct WorldLoadingFields
{
    float scaleX = 1.0f;
    float scaleY = 1.0f;
};

template <> struct FrontEndFields<FrontEnd::WorldLoadingView>
{
    using Fields = WorldLoadingFields;
    struct Lists
    {
    };

    [[nodiscard]] static GAME_API Fields Of(const FrontEnd::WorldLoadingView& view);
    [[nodiscard]] static GAME_API std::span<const std::string_view> Zones();

    template <typename Visit> static void Each(Fields& shown, const Fields& view, Lists& /*lists*/, Visit& visit)
    {
        visit("scaleX", shown.scaleX, view.scaleX);
        visit("scaleY", shown.scaleY, view.scaleY);
    }
};
} // namespace Client::GameGui
