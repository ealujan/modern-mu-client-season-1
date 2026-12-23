#include "Gui/DialogMixFields.h"

#include "ChaosMix/JewelBundleList.h"
#include "Gui/ListBarFields.h"
#include "Gui/ViewFields.h"
#include "Ui/DialogView.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Client::GameGui
{
namespace
{
DialogMixPieceFields TextPiece(const Ui::DialogRowView& row, std::string_view mode)
{
    return {.mode = std::string(mode),
            .text = row.text,
            .textX = static_cast<float>(row.x),
            .textY = static_cast<float>(row.y),
            .centered = row.centered,
            .font = row.font.empty() ? std::string("normal") : row.font,
            .ink = row.kind,
            .textTint = row.tint,
            .color = HexOf(row.color),
            .background = HexOf(row.background)};
}

DialogMixPieceFields ButtonPiece(const Ui::DialogButtonView& button, std::string_view mode)
{
    DialogMixPieceFields piece = TextPiece(button.labelRow, mode);
    piece.art = button.art;
    piece.state = button.state;
    piece.tint = std::string(Ui::MixTintOf(button.art, button.state));
    piece.x = button.x;
    piece.y = button.y;
    piece.width = button.width;
    piece.height = button.height;
    piece.textX -= button.x;
    piece.textY -= button.y;
    piece.zone = std::string(button.light.zone);
    piece.zoneIndex = button.light.index;
    piece.zoneX = static_cast<float>(button.light.box.x) - button.x;
    piece.zoneWidth = static_cast<float>(button.light.box.width);
    piece.press = std::string(button.press.zone);
    if (!piece.press.empty())
    {
        piece.pressX = static_cast<float>(button.press.box.x) - button.x;
        piece.pressY = static_cast<float>(button.press.box.y) - button.y;
        piece.pressWidth = static_cast<float>(button.press.box.width);
    }
    return piece;
}

std::vector<DialogListRowFields> ListRowsOf(const Ui::DialogView& view)
{
    std::vector<DialogListRowFields> rows;
    for (const Ui::DialogRowView& row : view.listRows)
    {
        const ChaosMix::BundleVeil veil = ChaosMix::BundleVeilOf(view.list, row.y);
        const bool chosen = !row.kind.empty();
        // 0x46f020: the veil leaves the alpha test off for its own text.
        rows.push_back({.text = row.text,
                        .x = row.x,
                        .y = row.y,
                        .color = HexOf(row.color),
                        .background = HexOf(row.background),
                        .mode = chosen ? "alpha-notest" : "alpha",
                        .chosen = chosen,
                        .veilX = veil.left,
                        .veilY = veil.top,
                        .veilWidth = veil.width});
    }
    return rows;
}
} // namespace

// The order of the game's drawing: the texts before each button, the button and its text; the bundle list before the
// button the view names; and the title last, in the normal blend (0x63140b).
DialogMixFields MixFieldsOf(const Ui::DialogView& view)
{
    DialogMixFields fields;
    if (!view.open || view.layer != Ui::DialogLayer::Mix)
        return fields;
    std::vector<DialogMixPieceFields>* into = &fields.before;
    std::string_view mode = "opaque";
    std::size_t row = 0;
    for (std::size_t index = 0; index <= view.buttons.size(); ++index)
    {
        const bool past = index == view.buttons.size();
        const std::size_t before = past ? view.rows.size() : view.buttons[index].rowsBefore;
        for (; row < before && view.rows[row].kind != "titulo-mezcla"; ++row)
            into->push_back(TextPiece(view.rows[row], mode));
        if (view.listShown && index == view.buttonsBeforeList)
        {
            into = &fields.after;
            // What the list leaves: its rows end without blend; without rows, the alpha test stays off.
            mode = view.listRows.empty() ? "alpha-notest" : "opaque";
        }
        if (!past)
            into->push_back(ButtonPiece(view.buttons[index], mode));
    }
    for (; row < view.rows.size(); ++row)
        into->push_back(TextPiece(view.rows[row], "alpha"));
    if (view.listShown)
    {
        ListBarFields bar = ListBarFieldsOf(view.list);
        bar.fillMode = "alpha-notest";
        fields.bar.push_back(bar);
        fields.listRows = ListRowsOf(view);
    }
    return fields;
}
} // namespace Client::GameGui
