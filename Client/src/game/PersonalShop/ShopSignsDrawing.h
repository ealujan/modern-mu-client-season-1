#pragma once

#include "GameApi.h"
#include "PersonalShop/ShopSignsView.h"

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

namespace Client::PersonalShop
{
// The ported drawing of the signs (0x452d50 and 0x452e50) from their view, when no document draws them.
GAME_API void DrawShopSignsView(const ShopSignsView& view, Render::Frame::ITextDrawer& text);
} // namespace Client::PersonalShop
