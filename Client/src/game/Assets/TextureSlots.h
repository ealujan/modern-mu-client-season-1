#pragma once

#include "Render/TextureSlot.h"

// The texture slots that several files draw, named after the file that the set uploading them puts there
// (TextureSets.h). The login (0x61c7c0) and the selection (0x61ca30) put other files in 0xc to 0x13.
namespace Client::Assets::TextureSlots
{
inline constexpr Render::TextureSlot LoginCharacterButtons{0xc}; // Interface\cha_bt.tga
inline constexpr Render::TextureSlot LoginServerButtons{0xd};    // Interface\server_b2_all.tga
inline constexpr Render::TextureSlot LoginServerLoadBar{0xe};    // Interface\server_b2_loding.jpg
inline constexpr Render::TextureSlot LoginServerDeco{0xf};       // Interface\server_deco_all.tga
inline constexpr Render::TextureSlot LoginMenuButton{0x10};      // Interface\server_menu_b_all.tga
inline constexpr Render::TextureSlot LoginCreditButton{0x11};    // Interface\server_credit_b_all.tga
inline constexpr Render::TextureSlot LoginDeco{0x12};            // Interface\deco.tga
inline constexpr Render::TextureSlot LoginBack{0x13};            // Interface\login_back.tga

inline constexpr Render::TextureSlot SelectionCharacterId{0xc};      // Interface\cha_id.tga
inline constexpr Render::TextureSlot SelectionCharacterButtons{0xd}; // Interface\cha_bt.tga
inline constexpr Render::TextureSlot SelectionDeco{0xe};             // Interface\deco.tga
inline constexpr Render::TextureSlot SelectionCreateButton{0xf};     // Interface\b_create.tga
inline constexpr Render::TextureSlot SelectionMenuButton{0x10};      // Interface\server_menu_b_all.tga
inline constexpr Render::TextureSlot SelectionConnectButton{0x11};   // Interface\b_connect.tga
inline constexpr Render::TextureSlot SelectionDeleteButton{0x12};    // Interface\b_delete.tga
inline constexpr Render::TextureSlot SelectionCharacterEx{0x13};     // Interface\character_ex.tga

inline constexpr Render::TextureSlot OkButton{0x724};       // Interface\message_ok_b_all.tga
inline constexpr Render::TextureSlot CancelButton{0x725};   // Interface\loding_cancel_b_all.tga
inline constexpr Render::TextureSlot OptionsBack3{0x72d};   // Interface\op1_back3.jpg
inline constexpr Render::TextureSlot OptionsButtons{0x72f}; // Interface\op1_b_all.tga

inline constexpr Render::TextureSlot Chrome01{0x5c0}; // Effect\Chrome01.jpg
inline constexpr Render::TextureSlot Bab2{0x5c1};     // Effect\bab2.jpg

// 0x61634e: the Gate models' textures start here, and each map's own models load theirs from here again.
inline constexpr Render::TextureSlot Gates{0x69};
// The textures of the selection's models (0x60d530) and the credits' illustrations (Interface\im1_1.jpg on).
inline constexpr Render::TextureSlot SelectionModelTextures{0x6f8};
inline constexpr Render::TextureSlot CreditIllustrations{0x6f8};
} // namespace Client::Assets::TextureSlots
