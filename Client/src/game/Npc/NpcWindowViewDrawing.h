#pragma once

#include "Kernel/WindowLayouts.h"
#include "Npc/NpcWindowViews.h"

// The ported drawing of the NPC shop, the warehouse and window 0x2000 from their views, at their layouts' places: what
// draws a window whose port is not filled (shop Task 5), until season1's documents replace it.
namespace Client::Ui
{
struct GameHudContext;
} // namespace Client::Ui

namespace Client::Npc
{
void DrawTheShopView(Ui::GameHudContext& context, const ShopView& view, const Kernel::ShopLayout& layout);
void DrawTheVaultView(Ui::GameHudContext& context, const VaultView& view, const Kernel::VaultLayout& layout);
void DrawTheAgreementView(Ui::GameHudContext& context, const AgreementView& view,
                          const Kernel::AgreementLayout& layout);
} // namespace Client::Npc
