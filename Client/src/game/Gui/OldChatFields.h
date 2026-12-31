#pragma once

#include "Gui/GuiModel.h"
#include "Gui/OldFriendsFields.h"
#include "Gui/OldWindowFields.h"
#include "Gui/ViewFields.h"
#include "Ui/LetterWindowViews.h"

#include <string>
#include <string_view>
#include <vector>

// The fields of the friend chat's document (charla.rml): its lines, the members' and the invites' lists, the line
// between them, the black under the input, the buttons and the input (social Task 8).
namespace Client::GameGui
{
// A chat line (0x460550): `sistema` or `miembro`, the speaker with ": " and the text, each in the colors it was drawn
// in.
struct OldChatLineFields
{
    std::string kind;
    OldTextFields name;
    OldTextFields text;

    friend bool operator==(const OldChatLineFields&, const OldChatLineFields&) = default;
};

struct EachChatLineField
{
    template <typename Line, typename Visit>
    void operator()(Line& shown, const OldChatLineFields& view, Visit& visit) const
    {
        visit("kind", shown.kind, view.kind);
        EachText("name", shown.name, view.name, visit);
        EachText("text", shown.text, view.text, visit);
    }
};

// 0x491ba0(x, y, h): the line between two lists, its three pieces' lefts and the blend they are drawn in.
struct OldSeparatorFields
{
    bool shown = false;
    float left = 0.0f;
    float middleLeft = 0.0f;
    float farLeft = 0.0f;
    float top = 0.0f;
    float height = 0.0f;
    std::string mode{"alpha"};

    friend bool operator==(const OldSeparatorFields&, const OldSeparatorFields&) = default;
};

template <typename Separator, typename Visit>
void EachSeparator(std::string_view prefix, Separator& shown, const OldSeparatorFields& view, Visit& visit)
{
    visit(FieldName(prefix, "Shown"), shown.shown, view.shown);
    visit(FieldName(prefix, "Left"), shown.left, view.left);
    visit(FieldName(prefix, "MiddleLeft"), shown.middleLeft, view.middleLeft);
    visit(FieldName(prefix, "FarLeft"), shown.farLeft, view.farLeft);
    visit(FieldName(prefix, "Top"), shown.top, view.top);
    visit(FieldName(prefix, "Height"), shown.height, view.height);
    visit(FieldName(prefix, "Mode"), shown.mode, view.mode);
}

// A button where the game put it: the document puts the template `s1-boton` at its corner.
struct OldPlacedFields
{
    bool shown = false;
    int left = 0;
    int top = 0;
    std::vector<OldButtonFields> button;
};

struct OldChatFields
{
    std::vector<OldBarFields> linesBar;
    std::vector<OldChatLineFields> lines;
    std::vector<OldBarFields> membersBar;
    std::vector<OldFriendRowFields> memberRows;
    std::vector<OldBarFields> invitesBar;
    std::vector<OldFriendRowFields> inviteRows;
    OldSeparatorFields invitesSeparator;
    OldSeparatorFields membersSeparator;
    float bottomLeft = 0.0f;
    float bottomWidth = 0.0f;
    float bottomLineTop = 0.0f;
    float bottomBarTop = 0.0f;
    bool inviteShown = false;
    int inviteLeft = 0;
    int inviteTop = 0;
    std::vector<OldButtonFields> invite;
    OldEditFields field;
    std::string fieldMode{"alpha"};
    bool sendShown = false;
    int sendLeft = 0;
    int sendTop = 0;
    std::vector<OldButtonFields> send;
};

struct OldChatLists
{
    std::vector<Gui::GuiRecord> linesBar;
    std::vector<Gui::GuiRecord> lines;
    std::vector<Gui::GuiRecord> membersBar;
    std::vector<Gui::GuiRecord> memberRows;
    std::vector<Gui::GuiRecord> invitesBar;
    std::vector<Gui::GuiRecord> inviteRows;
    std::vector<Gui::GuiRecord> invite;
    std::vector<Gui::GuiRecord> send;
};

template <typename Visit>
void EachChatField(OldChatFields& shown, const OldChatFields& view, OldChatLists& lists, Visit& visit)
{
    visit("chatLinesBar", ListOf<OldBarFields, EachBarField>(shown.linesBar, lists.linesBar), view.linesBar);
    visit("chatLines", ListOf<OldChatLineFields, EachChatLineField>(shown.lines, lists.lines), view.lines);
    visit("chatMembersBar", ListOf<OldBarFields, EachBarField>(shown.membersBar, lists.membersBar), view.membersBar);
    visit("chatMemberRows", ListOf<OldFriendRowFields, EachFriendRowField>(shown.memberRows, lists.memberRows),
          view.memberRows);
    visit("chatInvitesBar", ListOf<OldBarFields, EachBarField>(shown.invitesBar, lists.invitesBar), view.invitesBar);
    visit("chatInviteRows", ListOf<OldFriendRowFields, EachFriendRowField>(shown.inviteRows, lists.inviteRows),
          view.inviteRows);
    EachSeparator("chatInvitesSeparator", shown.invitesSeparator, view.invitesSeparator, visit);
    EachSeparator("chatMembersSeparator", shown.membersSeparator, view.membersSeparator, visit);
    visit("chatBottomLeft", shown.bottomLeft, view.bottomLeft);
    visit("chatBottomWidth", shown.bottomWidth, view.bottomWidth);
    visit("chatBottomLineTop", shown.bottomLineTop, view.bottomLineTop);
    visit("chatBottomBarTop", shown.bottomBarTop, view.bottomBarTop);
    visit("chatInviteShown", shown.inviteShown, view.inviteShown);
    visit("chatInviteLeft", shown.inviteLeft, view.inviteLeft);
    visit("chatInviteTop", shown.inviteTop, view.inviteTop);
    visit("chatInvite", ListOf<OldButtonFields, EachButtonField>(shown.invite, lists.invite), view.invite);
    EachEditField("chatField", shown.field, view.field, visit);
    visit("chatFieldMode", shown.fieldMode, view.fieldMode);
    visit("chatSendShown", shown.sendShown, view.sendShown);
    visit("chatSendLeft", shown.sendLeft, view.sendLeft);
    visit("chatSendTop", shown.sendTop, view.sendTop);
    visit("chatSend", ListOf<OldButtonFields, EachButtonField>(shown.send, lists.send), view.send);
}

[[nodiscard]] OldChatFields ChatFieldsOf(const Ui::ChatWindowView& view);
} // namespace Client::GameGui
