#include "Gui/OldWindowFields.h"

#include "Gui/PartyWindows.h"
#include "Render/PackedColor.h"
#include "Ui/EditView.h"
#include "Ui/OldControlViews.h"

#include <format>
#include <string>

namespace Client::GameGui
{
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

} // namespace Client::GameGui
