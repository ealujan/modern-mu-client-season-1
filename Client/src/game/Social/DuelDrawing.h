#pragma once

#include "GameApi.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Social/DuelView.h"
#include "Ui/KitColors.h"

// The ported drawing of the duel from its view (interface step 6, social Task 2): today's quads, with the colors and
// blends the original leaves. The duel's documents are checked against it until they draw the duel themselves.
namespace Client::Social
{
// 0x6c8e5c of each text of the duel: the fills leave the last in the DC and the drawing draws with each.
namespace DuelText
{
inline constexpr Render::PackedColor Shadow = Ui::KitColors::Black;
inline constexpr Render::PackedColor Hero = Ui::KitColors::Azure;
inline constexpr Render::PackedColor Versus = Ui::KitColors::Orange;
inline constexpr Render::PackedColor Rival{0xff1919ffu};
inline constexpr Render::PackedColor RequestName{0xff18cfffu};
inline constexpr Render::PackedColor Request{0xffdcdcdcu};
} // namespace DuelText

// 14. 0x5a6cc0, in the Hud top canvas: the band and its frame from center ∓ 150, the names, "vs" and the points.
GAME_API void DrawTheDuelScoreView(const DuelScoreView& view, Render::SpriteBatch& sprites,
                                   Render::Frame::ITextDrawer& text);

// The request's stage. 0x5f37f0: the box, the duel image, the yes and no buttons and the texts.
GAME_API void DrawTheDuelRequestView(const DuelRequestView& view, Render::SpriteBatch& sprites,
                                     Render::Frame::ITextDrawer& text);
} // namespace Client::Social
