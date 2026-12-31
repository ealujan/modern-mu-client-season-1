#include "Gui/FrontEndFields.h"
#include "FrontEnd/LoadingViews.h"

#include "FrontEnd/LoginViews.h"
#include "Gui/ViewFields.h"
#include "Render/Text/FontSet.h"
#include "Ui/Button.h"
#include "Ui/EditView.h"
#include "Ui/MenuBar.h"
#include "Ui/NoticeWindow.h"
#include "Ui/Notices.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Client::GameGui
{
namespace
{
// The groups of the list: two columns of ten and the 20 below, in the order the buttons are.
constexpr int GroupsPerColumn = 10;
constexpr int CenteredGroup = 20;

constexpr float MaxAlpha = 255.0f;

std::string Joined(std::string_view prefix, std::string_view name)
{
    std::string joined(prefix);
    joined += static_cast<char>(name.front() - 'a' + 'A');
    joined += name.substr(1);
    return joined;
}

// What a document reads of a fixed number of lines: the one at `index`, or none.
std::string LineAt(const std::vector<std::string>& lines, std::size_t index)
{
    return index < lines.size() ? lines[index] : std::string{};
}

float OpacityOf(std::uint8_t alpha)
{
    return static_cast<float>(alpha) / MaxAlpha;
}
} // namespace

std::string_view KindOf(Ui::ButtonState state)
{
    switch (state)
    {
    case Ui::ButtonState::Normal:
        return "normal";
    case Ui::ButtonState::Pressed:
        return "presionado";
    case Ui::ButtonState::Hover:
        return "encima";
    case Ui::ButtonState::Checked:
        return "marcado";
    case Ui::ButtonState::CheckedPressed:
        return "marcado-presionado";
    case Ui::ButtonState::CheckedHover:
        return "marcado-encima";
    case Ui::ButtonState::Disabled:
        return "desactivado";
    case Ui::ButtonState::CheckedDisabled:
        return "marcado-desactivado";
    }
    return "normal";
}

std::string_view KindOf(Ui::NoticeKind kind)
{
    switch (kind)
    {
    case Ui::NoticeKind::NoButton:
        return "sin-boton";
    case Ui::NoticeKind::Ok:
        return "aceptar";
    case Ui::NoticeKind::OkCancel:
        return "aceptar-cancelar";
    case Ui::NoticeKind::Code:
        return "codigo";
    }
    return "aceptar";
}

std::string_view KindOf(Render::Text::FontKind font)
{
    switch (font)
    {
    case Render::Text::FontKind::Normal:
        return "normal";
    case Render::Text::FontKind::Bold:
        return "bold";
    case Render::Text::FontKind::BigBold:
        return "bigbold";
    case Render::Text::FontKind::OtherFace12:
        return "other12";
    case Render::Text::FontKind::Credits:
        return "credits";
    }
    return "normal";
}

std::string_view KindOf(FrontEnd::LoginFocus focus)
{
    return focus == FrontEnd::LoginFocus::Account ? "cuenta" : "clave";
}

ButtonNames::ButtonNames(std::string_view prefix)
    : frame(Joined(prefix, "frame")), state(Joined(prefix, "state")), label(Joined(prefix, "label"))
{
}

EditNames::EditNames(std::string_view prefix)
    : text(Joined(prefix, "text")), masked(Joined(prefix, "masked")), multiline(Joined(prefix, "multiline")),
      firstColumn(Joined(prefix, "firstColumn")), caretRow(Joined(prefix, "caretRow")),
      caretColumn(Joined(prefix, "caretColumn")), caretPlace(Joined(prefix, "caretPlace")),
      selectionStart(Joined(prefix, "selectionStart")), selectionEnd(Joined(prefix, "selectionEnd")),
      blackUnder(Joined(prefix, "blackUnder")), rowHeight(Joined(prefix, "rowHeight")),
      visibleLines(Joined(prefix, "visibleLines")), measureFont(Joined(prefix, "measureFont")),
      lineCount(Joined(prefix, "lineCount"))
{
}

ButtonFields FieldsOf(const Ui::ButtonView& button)
{
    return ButtonFields{.frame = button.frame, .state = std::string(KindOf(button.state)), .label = button.label};
}

EditFields FieldsOf(const Ui::EditView& edit)
{
    return EditFields{.text = edit.text,
                      .masked = edit.masked,
                      .multiline = edit.multiline,
                      .firstColumn = edit.firstColumn,
                      .caretRow = edit.caretRow,
                      .caretColumn = edit.caretColumn,
                      .caretPlace = edit.caretPlace,
                      .selectionStart = edit.selectionStart,
                      .selectionEnd = edit.selectionEnd,
                      .blackUnder = edit.blackUnder,
                      .rowHeight = edit.rowHeight,
                      .visibleLines = edit.visibleLines,
                      .measureFont = std::string(KindOf(edit.dcFont)),
                      .lineCount = edit.lineCount};
}

LoginFields FrontEndFields<FrontEnd::LoginView>::Of(const FrontEnd::LoginView& view)
{
    return LoginFields{.left = view.left,
                       .top = view.top,
                       .account = FieldsOf(view.account),
                       .password = FieldsOf(view.password),
                       .focus = std::string(KindOf(view.focus)),
                       .ok = FieldsOf(view.ok),
                       .cancel = FieldsOf(view.cancel),
                       .accountLabel = view.accountLabel,
                       .passwordLabel = view.passwordLabel,
                       .title = view.title};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::LoginView>::Zones()
{
    static constexpr std::array<std::string_view, 5> Names{"window", "account", "password", "ok", "cancel"};
    return Names;
}

ServerListFields FrontEndFields<FrontEnd::ServerListView>::Of(const FrontEnd::ServerListView& view)
{
    ServerListFields fields;
    fields.left = view.left;
    fields.top = view.top;
    fields.descriptionHeight = view.descriptionHeight;
    fields.serversTop = view.serversTop;
    fields.loginMiddle = view.loginMiddle;
    fields.chosen = view.chosen;
    fields.chosenFlip = view.chosenFlip;
    fields.mostServers = view.mostServers;
    fields.descriptionShown = view.descriptionShown;
    fields.anyDescription = view.anyDescription;
    fields.description0 = LineAt(view.description, 0);
    fields.description1 = LineAt(view.description, 1);
    for (std::size_t index = 0; index < view.groups.size(); ++index)
    {
        const ButtonFields button = FieldsOf(view.groups[index]);
        const int group = static_cast<int>(index);
        const int column = group == CenteredGroup ? 2 : group / GroupsPerColumn;
        const int row = group == CenteredGroup ? 0 : group % GroupsPerColumn;
        fields.groups.push_back({.frame = button.frame,
                                 .state = button.state,
                                 .label = button.label,
                                 .index = group,
                                 .column = column,
                                 .row = row});
    }
    int serverIndex = 0;
    for (const FrontEnd::ServerButtonView& server : view.servers)
    {
        const ButtonFields button = FieldsOf(server.button);
        fields.servers.push_back({.frame = button.frame,
                                  .state = button.state,
                                  .label = button.label,
                                  .index = serverIndex++,
                                  .row = server.row,
                                  .loadWidth = server.loadWidth,
                                  .nonPvp = server.nonPvp,
                                  .name = server.name,
                                  .loadText = server.loadText,
                                  .load = server.load});
    }
    for (const FrontEnd::ServerFramePiece& piece : view.frame)
    {
        fields.frame.push_back({.left = piece.left,
                                .top = piece.top,
                                .width = piece.width,
                                .height = piece.height,
                                .u = piece.u,
                                .v = piece.v,
                                .line = piece.line});
    }
    fields.groupTwenty0 = LineAt(view.groupTwenty, 0);
    fields.groupTwenty1 = LineAt(view.groupTwenty, 1);
    fields.groupTwenty2 = LineAt(view.groupTwenty, 2);
    fields.groupTwentyColor = HexOf(view.groupTwentyColor);
    return fields;
}

std::span<const std::string_view> FrontEndFields<FrontEnd::ServerListView>::Zones()
{
    static constexpr std::array<std::string_view, 4> Names{"window", "group", "server", "description"};
    return Names;
}

MenuBarFields FrontEndFields<Ui::MenuBarView>::Of(const Ui::MenuBarView& view)
{
    return MenuBarFields{.left = view.left,
                         .top = view.top,
                         .width = view.width,
                         .menu = FieldsOf(view.menu),
                         .credit = FieldsOf(view.credit)};
}

std::span<const std::string_view> FrontEndFields<Ui::MenuBarView>::Zones()
{
    static constexpr std::array<std::string_view, 3> Names{"bar", "menu", "credit"};
    return Names;
}

CreditsFields FrontEndFields<FrontEnd::CreditsView>::Of(const FrontEnd::CreditsView& view)
{
    CreditsFields fields;
    fields.scaleX = view.scaleX;
    fields.scaleY = view.scaleY;
    fields.decoLeft = view.decoLeft;
    fields.decoTop = view.decoTop;
    fields.illustration = view.illustration;
    fields.illustrationOpacity = OpacityOf(view.illustrationAlpha);
    fields.title = view.title;
    fields.role = view.role;
    for (const FrontEnd::CreditsName& name : view.names)
        fields.names.push_back({.left = name.left, .width = name.width, .text = name.text});
    fields.bar0Opacity = OpacityOf(view.barAlphas[0]);
    fields.bar1Opacity = OpacityOf(view.barAlphas[1]);
    fields.bar2Opacity = OpacityOf(view.barAlphas[2]);
    fields.close = FieldsOf(view.close);
    return fields;
}

std::span<const std::string_view> FrontEndFields<FrontEnd::CreditsView>::Zones()
{
    static constexpr std::array<std::string_view, 1> Names{"close"};
    return Names;
}

EscapeFields FrontEndFields<FrontEnd::EscapeView>::Of(const FrontEnd::EscapeView& view)
{
    EscapeFields fields;
    fields.left = view.left;
    fields.top = view.top;
    fields.height = view.height;
    for (std::size_t index = 0; index < view.buttons.size(); ++index)
        fields.buttons[index] = FieldsOf(view.buttons[index]);
    fields.anotherServer = view.anotherServer;
    return fields;
}

std::span<const std::string_view> FrontEndFields<FrontEnd::EscapeView>::Zones()
{
    static constexpr std::array<std::string_view, 2> Names{"frame", "button"};
    return Names;
}

NoticeFields FrontEndFields<Ui::NoticeView>::Of(const Ui::NoticeView& view)
{
    return NoticeFields{.left = view.left,
                        .top = view.top,
                        .kind = std::string(KindOf(view.kind)),
                        .lineCount = static_cast<int>(view.lines.size()),
                        .line0 = LineAt(view.lines, 0),
                        .line1 = LineAt(view.lines, 1),
                        .textNumber = view.textNumber,
                        .code = view.code,
                        .ok = FieldsOf(view.ok),
                        .cancel = FieldsOf(view.cancel)};
}

std::span<const std::string_view> FrontEndFields<Ui::NoticeView>::Zones()
{
    static constexpr std::array<std::string_view, 4> Names{"box", "ok", "cancel", "code"};
    return Names;
}

LoginTextsFields FrontEndFields<FrontEnd::LoginTextsView>::Of(const FrontEnd::LoginTextsView& view)
{
    return LoginTextsFields{.leftShown = view.left.has_value(),
                            .rightShown = view.right.has_value(),
                            .versionShown = view.version.has_value(),
                            .left = view.left.value_or(std::string{}),
                            .right = view.right.value_or(std::string{}),
                            .version = view.version.value_or(std::string{}),
                            .leftX = view.leftX,
                            .textsTop = view.textsTop,
                            .versionTop = view.versionTop};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::LoginTextsView>::Zones()
{
    return {};
}

LoadingFields FrontEndFields<FrontEnd::LoadingView>::Of(const FrontEnd::LoadingView& view)
{
    return LoadingFields{.scaleX = view.scaleX, .scaleY = view.scaleY, .barWidth = view.barWidth};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::LoadingView>::Zones()
{
    return {};
}

WorldLoadingFields FrontEndFields<FrontEnd::WorldLoadingView>::Of(const FrontEnd::WorldLoadingView& view)
{
    return WorldLoadingFields{.scaleX = view.scaleX, .scaleY = view.scaleY};
}

std::span<const std::string_view> FrontEndFields<FrontEnd::WorldLoadingView>::Zones()
{
    return {};
}
} // namespace Client::GameGui
