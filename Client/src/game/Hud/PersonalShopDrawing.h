#pragma once

#include "Kernel/WindowLayouts.h"

// The personal shops' window drawn from its view, as the ported window drew it: without a port, until the window's
// document draws it (shop Task 11).
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Hud
{
struct PersonalShopView;

void DrawThePersonalShopView(Ui::GameHudContext& context, const PersonalShopView& view,
                             const Kernel::PersonalShopLayout& layout);
} // namespace Client::Hud
