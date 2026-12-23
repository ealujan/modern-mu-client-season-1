#pragma once

#include "Core/Expected.h"
#include "GameApi.h"
#include "Hud/HeroNoticesView.h"

#include <functional>
#include <string>

namespace Client::Render
{
class SpriteBatch;
} // namespace Client::Render

namespace Client::Render::Frame
{
class ITextDrawer;
} // namespace Client::Render::Frame

// The HUD's notices drawn from their view, as 0x42a660, 0x5ab810, 0x5ab210, 0x5aac20 and 0x5a736b drew them.
namespace Client::Hud
{
// What the icons' layer draws right after the hovered icon: its help box (0x42a735). Empty for none.
using AfterTheHoveredIcon = std::function<Core::Expected<void, std::string>()>;

[[nodiscard]] GAME_API Core::Expected<void, std::string>
DrawHeroNoticesView(HeroNoticeLayer layer, const HeroNoticesView& view, Render::SpriteBatch& sprites,
                    Render::Frame::ITextDrawer& text, const AfterTheHoveredIcon& afterTheHovered = {});
} // namespace Client::Hud
