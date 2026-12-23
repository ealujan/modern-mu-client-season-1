#include "Gui/BubbleWindows.h"

#include "Chat/BubblesView.h"
#include "Core/Expected.h"
#include "Gui/DocumentLayers.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/GuiUnits.h"
#include "Gui/ViewFields.h"
#include "PersonalShop/ShopSignsView.h"
#include "Render/SpriteBatch.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/SpriteVertex.h"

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

struct EachBoxField
{
    template <typename Box, typename Visit> void operator()(Box& shown, const BubbleBoxFields& view, Visit& visit) const
    {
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
        visit("width", shown.width, view.width);
        visit("rows", shown.rows, view.rows);
        visit("text", shown.text, view.text);
        visit("font", shown.font, view.font);
        visit("kind", shown.kind, view.kind);
        visit("chosen", shown.chosen, view.chosen);
    }
};

using BoxRecords = FieldList<BubbleBoxFields, EachBoxField>;
using SignRowRecords = FieldList<ShopSignRowFields, EachSignRowField>;
using PlaceRecords = FieldList<HeadPlaceFields, EachPlaceField>;

// 0x5563a4..0x5565ef: text 1104 as the prefix of its own width, and the title to its right.
void AddTheShopHeader(const Chat::BubbleView& bubble, const Chat::BubbleShopView& shop, BubblesFields& fields)
{
    const BubbleBoxFields header{.width = shop.headerWidth,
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
    title.width = bubble.width - shop.headerWidth;
    title.text = shop.title;
    title.prefixColumns = 0;
    fields.boxes.push_back(header);
    fields.places.push_back({.left = bubble.left, .top = shop.top});
    // A bubble narrower than text 1104 (its owner spoke and then opened the shop) leaves the title no column (Q-C978).
    if (title.width <= 0)
        return;
    fields.boxes.push_back(std::move(title));
    fields.places.push_back({.left = bubble.left + shop.headerWidth, .top = shop.top});
}

BubblesFields FieldsOf(const Chat::BubblesView& view)
{
    BubblesFields fields;
    for (const Chat::BubbleView& bubble : view.bubbles)
    {
        if (bubble.shop)
            AddTheShopHeader(bubble, *bubble.shop, fields);
        for (const Chat::BubbleLineView& line : bubble.lines)
        {
            fields.boxes.push_back({.width = bubble.width,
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
            fields.places.push_back({.left = bubble.left, .top = line.top});
        }
    }
    return fields;
}

// The signs' rows and places; `ink` and `mode` are the fill's.
ShopSignsFields FieldsOf(const PersonalShop::ShopSignsView& view)
{
    ShopSignsFields fields;
    for (const PersonalShop::ShopSignView& sign : view.signs)
    {
        for (const PersonalShop::ShopSignRowView& row : sign.rows)
        {
            fields.rows.push_back({.width = row.width,
                                   .rows = row.rows,
                                   .text = row.text,
                                   .font = row.bold ? "bold" : "normal",
                                   .kind = row.kind,
                                   .chosen = sign.chosen});
            fields.places.push_back({.left = row.left, .top = row.top});
        }
    }
    return fields;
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

BubblesModel::BubblesModel()
{
    FieldBinder bind(m_model);
    const BoxRecords boxes{.shown = m_shown.boxes, .records = m_boxes, .each = {}};
    bind("boxes", boxes, m_shown.boxes);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    bind("places", places, m_shown.places);
}

Gui::GuiModel& BubblesModel::Model()
{
    return m_model;
}

void BubblesModel::Fill(const Chat::BubblesView& view)
{
    FieldFiller fill(m_model);
    const BubblesFields fields = FieldsOf(view);
    const BoxRecords boxes{.shown = m_shown.boxes, .records = m_boxes, .each = {}};
    fill("boxes", boxes, fields.boxes);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    fill("places", places, fields.places);
}

ShopSignsModel::ShopSignsModel()
{
    FieldBinder bind(m_model);
    const SignRowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    bind("rows", rows, m_shown.rows);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    bind("places", places, m_shown.places);
    bind("ink", m_shown.ink, m_shown.ink);
    bind("mode", m_shown.mode, m_shown.mode);
}

Gui::GuiModel& ShopSignsModel::Model()
{
    return m_model;
}

void ShopSignsModel::Fill(const PersonalShop::ShopSignsView& view, const Render::Color& ink, Render::BlendMode blend)
{
    FieldFiller fill(m_model);
    const SignRowRecords rows{.shown = m_shown.rows, .records = m_rows, .each = {}};
    const ShopSignsFields fields = FieldsOf(view);
    fill("rows", rows, fields.rows);
    const PlaceRecords places{.shown = m_shown.places, .records = m_places, .each = {}};
    fill("places", places, fields.places);
    fill("ink", m_shown.ink, std::format("{} {} {} {}", ink.red, ink.green, ink.blue, ink.alpha));
    fill("mode", m_shown.mode, ModeOf(blend));
}

Core::Expected<std::unique_ptr<BubbleWindows>, std::string> BubbleWindows::Open(Gui::GuiHost& host)
{
    std::unique_ptr<BubbleWindows> windows(new BubbleWindows());
    auto bubbles = DocumentLayers::Open(host, windows->m_bubbles.Model(), BubblesDocuments, Gui::GuiUnits::AreaPixels);
    if (!bubbles.HasValue())
        return Core::Unexpected(std::move(bubbles).Error());
    windows->m_bubbleLayer = std::move(bubbles).Value();
    auto signs = DocumentLayers::Open(host, windows->m_signs.Model(), ShopSignsDocuments, Gui::GuiUnits::AreaPixels);
    if (!signs.HasValue())
        return Core::Unexpected(std::move(signs).Error());
    windows->m_signLayer = std::move(signs).Value();
    return windows;
}

BubbleWindows::BubbleWindows() = default;

BubbleWindows::~BubbleWindows() = default;

void BubbleWindows::ShowTheBubbles(const Chat::BubblesView& view, const Render::CanvasTransform& canvas)
{
    m_bubbles.Fill(view);
    m_bubbleLayer->Show(0, canvas);
}

void BubbleWindows::DrawTheBubbles(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_bubbleLayer->Draw(0, canvas, list);
}

void BubbleWindows::ShowTheSigns(const PersonalShop::ShopSignsView& view, const Render::Color& ink,
                                 Render::BlendMode blend, const Render::CanvasTransform& canvas)
{
    m_signs.Fill(view, ink, blend);
    m_signLayer->Show(0, canvas);
}

void BubbleWindows::DrawTheSigns(const Render::CanvasTransform& canvas, Render::GuiDrawList& list)
{
    m_signLayer->Draw(0, canvas, list);
}
} // namespace Client::GameGui
