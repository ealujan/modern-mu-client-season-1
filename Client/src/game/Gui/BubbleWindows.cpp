#include "Gui/BubbleWindows.h"

#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Gui/DocumentLayers.h"
#include "Gui/FieldsModel.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/ViewFields.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/BlendMode.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/OriginalQuad.h"
#include "Render/ScreenLayout.h"
#include "Render/SpriteVertex.h"
#include "Render/Text/TextLayout.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Client::GameGui
{
namespace
{
struct EachPlaceField
{
    template <typename Place, typename Visit>
    void operator()(Place& shown, const HeadPlaceFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
    }
};

struct EachBubblePlaceField
{
    template <typename Place, typename Visit>
    void operator()(Place& shown, const BubblePlaceFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("heldLeft", shown.heldLeft, view.heldLeft);
        visit("heldTop", shown.heldTop, view.heldTop);
        visit("held", shown.held, view.held);
    }
};

struct EachBoxField
{
    template <typename Box, typename Visit> void operator()(Box& shown, const BubbleBoxFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        visit("rows", shown.rows, view.rows);
        visit("text", shown.text, view.text);
        visit("shop", shown.shop, view.shop);
        visit("chosen", shown.chosen, view.chosen);
        visit("swapped", shown.swapped, view.swapped);
        visit("textKind", shown.textKind, view.textKind);
        visit("backgroundKind", shown.backgroundKind, view.backgroundKind);
        visit("prefixColumns", shown.prefixColumns, view.prefixColumns);
        visit("prefixKind", shown.prefixKind, view.prefixKind);
        visit("clampY", shown.clampY, view.clampY);
    }
};

struct EachSignRowField
{
    template <typename Row, typename Visit>
    void operator()(Row& shown, const ShopSignRowFields& view, Visit& visit) const
    {
        visit("left", shown.left, view.left);
        visit("top", shown.top, view.top);
        visit("width", shown.width, view.width);
        visit("rows", shown.rows, view.rows);
        visit("text", shown.text, view.text);
        visit("font", shown.font, view.font);
        visit("kind", shown.kind, view.kind);
        visit("chosen", shown.chosen, view.chosen);
    }
};

using PlaceRecords = FieldList<HeadPlaceFields, EachPlaceField>;
using BubblePlaceRecords = FieldList<BubblePlaceFields, EachBubblePlaceField>;

// 0x5563a4..0x5565ef: text 1104 as the prefix of its own width, and the title to its right.
void AddTheShopHeader(const Chat::BubbleView& bubble, const Chat::BubbleShopView& shop, BubbleFields& fields)
{
    const BubbleBoxFields header{.left = 0,
                                 .top = shop.top - bubble.top,
                                 .width = shop.headerWidth,
                                 .rows = shop.rows,
                                 .text = shop.header,
                                 .shop = true,
                                 .chosen = shop.chosen,
                                 .swapped = false,
                                 .textKind = shop.nameKind,
                                 .backgroundKind = shop.nameKind,
                                 .prefixColumns = shop.headerWidth,
                                 .prefixKind = shop.headerKind,
                                 .clampY = shop.clampY ? 1 : 0};
    BubbleBoxFields title = header;
    title.left = shop.headerWidth;
    title.width = bubble.width - shop.headerWidth;
    title.text = shop.title;
    title.prefixColumns = 0;
    fields.boxes.push_back(header);
    // A bubble narrower than text 1104 (its owner spoke and then opened the shop) leaves the title no column (Q-C978).
    if (title.width <= 0)
        return;
    fields.boxes.push_back(std::move(title));
}

BubbleFields BoxesOf(const Chat::BubbleView& bubble)
{
    BubbleFields fields;
    if (bubble.shop)
        AddTheShopHeader(bubble, *bubble.shop, fields);
    for (const Chat::BubbleLineView& line : bubble.lines)
    {
        fields.boxes.push_back({.left = 0,
                                .top = line.top - bubble.top,
                                .width = bubble.width,
                                .rows = line.rows,
                                .text = line.text,
                                .shop = false,
                                .chosen = false,
                                .swapped = line.swapped,
                                .textKind = line.textKind,
                                .backgroundKind = line.backgroundKind,
                                .prefixColumns = line.prefixColumns,
                                .prefixKind = line.prefixKind,
                                .clampY = line.clampY ? 1 : 0});
    }
    return fields;
}

// The pixel row where the bar starts: 48 units of the Hud canvas, under the world's pass (0x620db0(0, 0, w, 432)).
int BarTopOf(Core::PixelSize screen)
{
    constexpr float BarTop = 432.0f;
    const Render::CanvasTransform hud = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
    return static_cast<int>(std::floor(hud.Y(BarTop)));
}

// `bubble`'s place, and the one that BoxedQuad's rule for a box gives to all its `boxes` as one, with the room that a
// plate may take around them: letters wider than the game's, soft ends and a line. For the bar that rule leaves 47
// 640ths of the screen's height, less than the 48 480ths it has while the Hud fills the screen: the bubble stops over
// both.
BubblePlaceFields PlaceOf(const Chat::BubbleView& bubble, const std::vector<BubbleBoxFields>& boxes,
                          Core::PixelSize screen)
{
    constexpr int SideRoom = 24;
    constexpr int LineRoom = 1;
    int first = 0;
    int end = 0;
    bool clampY = false;
    for (const BubbleBoxFields& box : boxes)
    {
        first = std::min(first, box.top);
        end = std::max(end, box.top + box.rows);
        clampY = clampY || box.clampY != 0;
    }
    first -= LineRoom;
    end += LineRoom;
    const Render::OriginalQuad plate = Render::Text::BoxedQuad(
        bubble.left - SideRoom, bubble.top + first, bubble.width + 2 * SideRoom, end - first, clampY, screen);
    const int left = static_cast<int>(plate.x) + SideRoom;
    const int top = static_cast<int>(plate.y) - first;
    const int overTheBar = clampY ? std::min(top, BarTopOf(screen) - end) : top;
    return {.left = bubble.left,
            .top = bubble.top,
            .heldLeft = left,
            .heldTop = overTheBar,
            .held = left != bubble.left || overTheBar != bubble.top};
}

BubblesFields FieldsOf(const Chat::BubblesView& view, Core::PixelSize screen)
{
    BubblesFields fields;
    for (const Chat::BubbleView& bubble : view.bubbles)
    {
        fields.bubbles.push_back(BoxesOf(bubble));
        fields.places.push_back(PlaceOf(bubble, fields.bubbles.back().boxes, screen));
    }
    return fields;
}

// The signs, each at its first row, and their places; `ink` and `mode` are the fill's.
ShopSignsFields FieldsOf(const PersonalShop::ShopSignsView& view)
{
    ShopSignsFields fields;
    for (const PersonalShop::ShopSignView& sign : view.signs)
    {
        if (sign.rows.empty())
            continue;
        const HeadPlaceFields place{.left = sign.rows.front().left, .top = sign.rows.front().top};
        ShopSignFields shown;
        for (const PersonalShop::ShopSignRowView& row : sign.rows)
        {
            shown.rows.push_back({.left = row.left - place.left,
                                  .top = row.top - place.top,
                                  .width = row.width,
                                  .rows = row.rows,
                                  .text = row.text,
                                  .font = row.bold ? "bold" : "normal",
                                  .kind = row.kind,
                                  .chosen = sign.chosen});
        }
        fields.signs.push_back(std::move(shown));
        fields.places.push_back(place);
    }
    return fields;
}

// The heads as records: each with no field of its own and its boxes as its list `name`.
template <typename Head, typename Box, typename EachField>
std::vector<Gui::GuiRecord> RecordsOfHeads(const std::vector<Head>& heads, std::vector<Box> Head::*boxes,
                                           const char* name, EachField each)
{
    std::vector<Gui::GuiRecord> records;
    records.reserve(heads.size());
    for (const Head& head : heads)
        records.push_back({.fields = {}, .lists = {{.name = name, .records = RecordsOf(head.*boxes, each)}}});
    return records;
}

std::string ModeOf(Render::BlendMode blend)
{
    switch (blend)
    {
    case Render::BlendMode::Opaque:
        return "opaque";
    case Render::BlendMode::Additive:
        return "additive";
    case Render::BlendMode::Alpha:
        break;
    }
    return "alpha";
}
} // namespace

BubblesModel::BubblesModel() : FieldsModel(BubblesModelName)
{
    m_model.Bind("bubbles", &m_bubbles, {},
                 {{.name = "boxes", .itemFields = ItemFieldNames<BubbleBoxFields>(EachBoxField{})}});
    FieldBinder bind(m_model);
    const BubblePlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    bind("places", places, m_shown.places);
}

void BubblesModel::Fill(const Chat::BubblesView& view, Core::PixelSize screen)
{
    FieldFiller fill(m_model);
    BubblesFields fields = FieldsOf(view, screen);
    const BubblePlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    fill("places", places, fields.places);
    if (m_shown.bubbles == fields.bubbles)
        return;
    m_shown.bubbles = std::move(fields.bubbles);
    m_bubbles = RecordsOfHeads(m_shown.bubbles, &BubbleFields::boxes, "boxes", EachBoxField{});
    m_model.Changed("bubbles");
}

ShopSignsModel::ShopSignsModel() : FieldsModel(ShopSignsModelName)
{
    m_model.Bind("signs", &m_signs, {},
                 {{.name = "rows", .itemFields = ItemFieldNames<ShopSignRowFields>(EachSignRowField{})}});
    FieldBinder bind(m_model);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    bind("places", places, m_shown.places);
    bind("ink", m_shown.ink, m_shown.ink);
    bind("mode", m_shown.mode, m_shown.mode);
}

void ShopSignsModel::Fill(const PersonalShop::ShopSignsView& view)
{
    FieldFiller fill(m_model);
    ShopSignsFields fields = FieldsOf(view);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    fill("places", places, fields.places);
    if (m_shown.signs != fields.signs)
    {
        m_shown.signs = std::move(fields.signs);
        m_signs = RecordsOfHeads(m_shown.signs, &ShopSignFields::rows, "rows", EachSignRowField{});
        m_model.Changed("signs");
    }
    fill("ink", m_shown.ink, std::format("{} {} {} {}", view.ink.red, view.ink.green, view.ink.blue, view.ink.alpha));
    fill("mode", m_shown.mode, ModeOf(view.blend));
}

Core::Expected<std::unique_ptr<BubbleWindows>, std::string> BubbleWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<BubbleWindows> windows(new BubbleWindows());
    if (auto opened = DocumentLayers::OpenEach(host, {{.layers = windows->m_bubbleLayer,
                                                       .model = windows->m_bubbles.Model(),
                                                       .documents = BubblesDocuments,
                                                       .units = Gui::GuiUnits::AreaPixels},
                                                      {.layers = windows->m_signLayer,
                                                       .model = windows->m_signs.Model(),
                                                       .documents = ShopSignsDocuments,
                                                       .units = Gui::GuiUnits::AreaPixels}});
        !opened.HasValue())
        return Core::Unexpected(std::move(opened).Error());
    return windows;
}

void BubbleWindows::ShowTheBubbles(const Chat::BubblesView& view, const Render::CanvasTransform& canvas)
{
    m_bubbles.Fill(view, canvas.area);
    m_bubbleLayer->Show(0, canvas);
}

void BubbleWindows::DrawTheBubbles(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_bubbleLayer->Draw(0, canvas, list);
}

void BubbleWindows::ShowTheSigns(const PersonalShop::ShopSignsView& view, const Render::CanvasTransform& canvas)
{
    m_signs.Fill(view);
    m_signLayer->Show(0, canvas);
}

void BubbleWindows::DrawTheSigns(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_signLayer->Draw(0, canvas, list);
}
} // namespace Client::GameGui
