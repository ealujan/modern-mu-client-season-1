#pragma once

#include "Render/BlendMode.h"
#include "Render/SpriteVertex.h"

#include <functional>
#include <string>
#include <vector>

// The personal shops' signs as plain data (interface step 6, family 5): what the HUD's stage 13 (0x451c20) leaves of
// each sign it draws, after the place, the spread and each row's clamp. Texts in UTF-8; a colour is a kind
// (Kernel/ShopTitles), not a value. Places are area pixels.
namespace Client::PersonalShop
{
// One row's quad (0x452d50 and 0x452e50).
struct ShopSignRowView
{
    int left = 0;
    int top = 0;
    int width = 0;
    int rows = 0;
    std::string text;
    bool bold = false;
    std::string kind;
};

struct ShopSignView
{
    // Text 1104, the name and the title's lines, in the order they are drawn.
    std::vector<ShopSignRowView> rows;
    // +0x60: the chosen one's blink, with its other colours.
    bool chosen = false;
};

struct ShopSignsView
{
    // One per sign drawn, in the map's order.
    std::vector<ShopSignView> signs;
    // The colour and the blend they are drawn with. The colour is always the white that the HUD sets after the macro
    // time, which nothing between them changes; the blend is the last piece's before them.
    Render::Color ink{};
    Render::BlendMode blend = Render::BlendMode::Alpha;
};

// What the HUD asks of the signs' document, which it cannot name (game/Gui is above it). ModuleStates carries a
// pointer to it; without one, nothing is drawn.
struct ShopSignsPorts
{
    std::function<void(const ShopSignsView&)> show;
};
} // namespace Client::PersonalShop
