#include "Gui/OldChatFields.h"

#include "Gui/OldFriendsFields.h"
#include "Gui/OldWindowFields.h"
#include "Math/X87.h"
#include "Ui/FriendWindowViews.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"

#include <optional>
#include <string>
#include <vector>

namespace Client::GameGui
{
namespace
{
using Math::F32;

// 0x491ba0: the two edges at x and x + 4, the middle 3 wide at x + 1.
constexpr double SeparatorFarEdge = 4.0;
constexpr double SeparatorMiddleX = 1.0;

// The blend the batch is in while the draw goes: the alpha blend (with its test), without the test after an untextured
// rectangle, or the opaque one.
struct BatchState
{
    std::string mode{"alpha"};

    // 0x461890's bar: the arrows in the state, then the track's untextured rectangles.
    [[nodiscard]] OldBarFields BarOf(const Ui::OldListFrame& frame)
    {
        const std::string edge = mode == "opaque" ? "opaque" : "alpha-notest";
        OldBarFields bar = BarFieldsOf(frame, mode, edge);
        mode = edge;
        return bar;
    }
};

OldFriendRowFields RowOf(const Ui::FriendRowView& row)
{
    return OldFriendRowFields{
        .band = BandFieldsOf(row.band), .name = TextFieldsOf(row.name), .place = TextFieldsOf(row.place)};
}

// A friend list (0x47a810 over 0x460970): its bar and its rows, each of which leaves the opaque blend.
void FillTheList(BatchState& state, const Ui::FriendListView& list, std::vector<OldBarFields>& bar,
                 std::vector<OldFriendRowFields>& rows)
{
    bar = {state.BarOf(list.frame)};
    for (const Ui::FriendRowView& row : list.rows)
        rows.push_back(RowOf(row));
    if (!list.rows.empty())
        state.mode = "opaque";
}

OldSeparatorFields SeparatorOf(const Ui::ListSeparatorView& line, const std::string& mode)
{
    OldSeparatorFields fields;
    fields.shown = true;
    fields.left = line.left;
    fields.middleLeft = F32(static_cast<double>(line.left) + SeparatorMiddleX);
    fields.farLeft = F32(static_cast<double>(line.left) + SeparatorFarEdge);
    fields.top = line.top;
    fields.height = line.height;
    fields.mode = mode;
    return fields;
}

void FillTheButton(const Ui::OldButtonView& button, bool shown, bool& flag, int& left, int& top,
                   std::vector<OldButtonFields>& fields)
{
    flag = shown;
    left = button.left;
    top = button.top;
    fields = {ButtonFieldsOf(button)};
}
} // namespace

OldChatFields ChatFieldsOf(const Ui::ChatWindowView& view)
{
    OldChatFields fields;
    BatchState state;
    fields.linesBar = {state.BarOf(view.linesFrame)};
    for (const Ui::ChatLineView& line : view.lines)
        fields.lines.push_back(
            OldChatLineFields{.kind = line.kind, .name = TextFieldsOf(line.name), .text = TextFieldsOf(line.text)});
    if (!view.lines.empty())
        state.mode = "opaque";
    if (view.members)
        FillTheList(state, *view.members, fields.membersBar, fields.memberRows);
    if (view.invites)
    {
        FillTheList(state, *view.invites, fields.invitesBar, fields.inviteRows);
        state.mode = "alpha-notest";
        fields.invitesSeparator = SeparatorOf(*view.invitesSeparator, "alpha");
    }
    if (view.membersSeparator)
        fields.membersSeparator = SeparatorOf(*view.membersSeparator, state.mode);
    fields.bottomLeft = view.bottom.left;
    fields.bottomWidth = view.bottom.width;
    fields.bottomLineTop = view.bottom.lineTop;
    fields.bottomBarTop = view.bottom.barTop;
    // The invite button goes back to the opaque blend unless it is disabled; the EDIT is drawn in what is left.
    FillTheButton(view.inviteButton, true, fields.inviteShown, fields.inviteLeft, fields.inviteTop, fields.invite);
    fields.field = EditFieldsOf(view.field);
    fields.fieldMode = view.inviteButton.kind == "deshabilitado" ? "alpha" : "opaque";
    FillTheButton(view.sendButton, view.sendShown, fields.sendShown, fields.sendLeft, fields.sendTop, fields.send);
    return fields;
}
} // namespace Client::GameGui
