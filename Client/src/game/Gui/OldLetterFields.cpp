#include "Gui/OldLetterFields.h"

#include "Gui/OldFriendsFields.h"
#include "Gui/OldWindowFields.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldControlViews.h"

#include <cstddef>
#include <string>
#include <vector>

namespace Client::GameGui
{
namespace
{
OldButtonRowFields ButtonRowOf(const std::vector<Ui::OldButtonView>& buttons)
{
    OldButtonRowFields row;
    row.count = static_cast<int>(buttons.size());
    for (std::size_t at = 0; at < buttons.size() && at < MaxLetterButtons; ++at)
    {
        row.lefts[at] = buttons[at].left;
        row.tops[at] = buttons[at].top;
        row.buttons[at] = {ButtonFieldsOf(buttons[at])};
    }
    return row;
}

// 0x468970's bar of the body's EDIT: the arrows in the blend the EDIT left, the track's rectangles in the alpha blend
// and the thumb in the opaque one.
OldBarFields EditBarOf(const Ui::EditBarView& bar, const std::string& mode)
{
    OldBarFields fields;
    fields.arrowX = bar.arrowX;
    fields.upY = bar.upTop;
    fields.downY = bar.downTop;
    fields.upPressed = bar.upPressed;
    fields.downPressed = bar.downPressed;
    fields.trackX1 = bar.innerEdgeX;
    fields.trackX2 = bar.outerEdgeX;
    fields.trackTop = bar.trackTop;
    fields.track = bar.trackHeight;
    fields.thumbX = bar.thumbX;
    fields.thumbWidth = bar.thumbWidth;
    fields.thumbTop = bar.thumbTop;
    fields.thumbHeight = bar.thumbHeight;
    fields.tipY = bar.thumbTipTop;
    fields.mode = mode;
    fields.edgeMode = "alpha-notest";
    fields.thumbMode = "opaque";
    return fields;
}
} // namespace

OldReadFields ReadFieldsOf(const Ui::LetterReadView& view)
{
    OldReadFields fields;
    fields.bodyBar = {BarFieldsOf(view.bodyFrame, "alpha", "alpha-notest")};
    for (const Ui::OldText& line : view.body)
        fields.body.push_back(OldBodyLineFields{.line = TextFieldsOf(line)});
    fields.left = view.left;
    fields.width = view.width;
    fields.buttonsWidth = view.buttonsWidth;
    fields.buttonsLineTop = view.buttonsLineTop;
    fields.buttonsBarTop = view.buttonsBarTop;
    fields.portraitSide = view.portraitSide;
    fields.portraitLineLeft = view.portraitLineLeft;
    fields.headerLineTop = view.headerLineTop;
    fields.headerTop = view.headerTop;
    // Each row of the body goes back to the opaque blend; the bar's rectangles took the alpha test away.
    fields.mode = view.body.empty() ? "alpha-notest" : "opaque";
    fields.header = TextFieldsOf(view.header);
    fields.buttons = ButtonRowOf(view.buttons);
    return fields;
}

OldWriteFields WriteFieldsOf(const Ui::LetterWriteView& view)
{
    OldWriteFields fields;
    fields.left = view.left;
    fields.width = view.width;
    fields.headerTop = view.headerTop;
    fields.headerLine1Top = view.headerLine1Top;
    fields.headerLine2Top = view.headerLine2Top;
    fields.bottomTop = view.bottomTop;
    fields.toLabel = BoxedFieldsOf(view.toLabel);
    fields.subjectLabel = BoxedFieldsOf(view.subjectLabel);
    fields.to = EditFieldsOf(view.to);
    fields.subject = EditFieldsOf(view.subject);
    fields.body = EditFieldsOf(view.body);
    if (view.body.bar)
        fields.bodyBar = {EditBarOf(*view.body.bar, fields.mode)};
    fields.buttons = ButtonRowOf(view.buttons);
    return fields;
}
} // namespace Client::GameGui
