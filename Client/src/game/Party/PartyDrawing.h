#pragma once

#include "GameApi.h"
#include "Party/PartyView.h"
#include "Render/Frame/ITextDrawer.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/TextStyle.h"

#include <cstdint>

// The ported drawing of the party from its view (interface step 6, social Task 2), at the HUD's two points: today's
// quads, with the colors and blends the original leaves. The season1 documents are checked against it until they draw
// the party themselves.
namespace Client::Party
{
// 0x6c8e5c and 0x6c8e64 of each text of the party: the fills leave them in the DC and the drawing draws with them.
namespace PartyText
{
inline constexpr Render::Text::TextColors Title{.text = Render::PackedColor{0xffdcdcdcu},
                                                .background = Render::PackedColor{0xff141414u}};
inline constexpr Render::Text::TextColors Line{.text = Render::PackedColor{0xffe6e6e6u}};
inline constexpr Render::Text::TextColors Closed{.text = Render::PackedColor{0xffffffffu}};
inline constexpr Render::Text::TextColors Leader{.text = Render::PackedColor{0xffffffffu},
                                                 .background = Render::PackedColor{0xff962828u}};
inline constexpr Render::Text::TextColors Member{.text = Render::PackedColor{0xffffe6d2u}};
inline constexpr Render::Text::TextColors MemberData{.text = Render::PackedColor{0xffd2e6ffu}};
inline constexpr Render::Text::TextColors KickHelp{.text = Render::PackedColor{0xffffffffu},
                                                   .background = Render::PackedColor{0xff000000u}};
} // namespace PartyText

// 18, open. 0x5f0be0 from the corner: the back, the title, the empty party's lines or the members with their kick
// buttons and helps, and the close button with its help.
GAME_API void DrawTheOpenParty(const PartyView& view, std::int32_t x, std::int32_t y, Render::SpriteBatch& sprites,
                               Render::Frame::ITextDrawer& text);

// 18, closed. 0x5f130a: the right-hand list.
GAME_API void DrawTheClosedParty(const PartyView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);

// 3. 0x5a89b0: the bars over the heads.
GAME_API void DrawThePartyBars(const PartyView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text);
} // namespace Client::Party
