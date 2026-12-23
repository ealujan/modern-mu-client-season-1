#include "PersonalShop/ShopSignsDrawing.h"
#include "PersonalShop/ShopSignsView.h"

#include "Core/Windows1252BestFit.h"
#include "Kernel/ShopTitles.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"

#include <string>

namespace Client::PersonalShop
{
void DrawShopSignsView(const ShopSignsView& view, Render::Frame::ITextDrawer& text)
{
    for (const ShopSignView& sign : view.signs)
    {
        for (const ShopSignRowView& row : sign.rows)
        {
            const Kernel::ShopSignRowColors colors = Kernel::ShopSignColorsOfKind(row.kind, sign.chosen);
            // The view's texts are decoded Windows-1252, which encodes back byte for byte.
            text.DrawBoxed(
                row.left, row.top, Core::EncodeWindows1252Xp(row.text).value_or(std::string{}),
                Render::Text::TextStyle{.font =
                                            row.bold ? Render::Text::FontKind::Bold : Render::Text::FontKind::Normal,
                                        .colors = {.text = colors.text, .background = colors.background}},
                Render::Text::BoxShape{
                    .width = row.width, .rows = row.rows, .prefixColumns = 0, .prefixColor = Render::PackedColor{}},
                false);
        }
    }
}
} // namespace Client::PersonalShop
