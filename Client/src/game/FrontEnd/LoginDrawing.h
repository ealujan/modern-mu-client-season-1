#pragma once

#include "Core/PixelSize.h"
#include "GameApi.h"
#include "FrontEnd/LoginViews.h"
#include "Render/PackedColor.h"
#include "Render/SpriteBatch.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Render/Frame/ITextDrawer.h"
#include "Ui/OldControls.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/Widget.h"

// The login's windows drawn from their views, as each window's Draw drew them before they filled views (front end Task
// 3): the ported drawing that stays until the season1 documents draw the login (front end Task 4), which deletes it.
// The bar's and the notice's (Ui/MenuBarDrawing.h, Ui/NoticeDrawing.h) and the Esc window's (FrontEnd/EscapeDrawing.h)
// are beside it.
namespace Client::FrontEnd
{
// The font DAT_05763554, the text in white (DAT_006c8e5c) and the background at 0x80000000 (DAT_006c8e64).
inline constexpr Render::Text::TextStyle LoginTextStyle{
    Render::Text::FontKind::Normal,
    Render::Text::TextColors{Render::PackedColor{0xffffffff}, Render::PackedColor{0x80000000}}};

// 0x641990 with normal blending (Q-C80): the background, the fields, the buttons, the two EDITs (the windows' own, for
// their box and colors; what they show is the view's) and the labels.
GAME_API void DrawLoginWindow(const LoginView& view, const Ui::OldEdit& account, const Ui::OldEdit& password,
                              const Ui::OldWindowDrawContext& context, const Ui::TextureSizes& sizes,
                              Core::PixelSize screen);

// 0x6463b0 with normal blending (the batch arrives with the arena's additive one, Q-C80): the box, the frame pieces
// with the description lines, the buttons with their labels, the bars and, with group 20, its three texts.
GAME_API void DrawServerList(const ServerListView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                             const Ui::TextureSizes& sizes, Core::PixelSize screen);

// 0x66a050 and 0x63f6b0, on the center canvas the scene sets for the credits.
GAME_API void DrawCredits(const CreditsView& view, Render::SpriteBatch& sprites, Render::Frame::ITextDrawer& text,
                          const Ui::TextureSizes& sizes, Core::PixelSize screen);

// The two texts meeting at the middle, on the center canvas; the version, at the left edge, on the left one.
GAME_API void DrawLoginTexts(const LoginTextsView& view, Render::SpriteBatch& sprites,
                             Render::Frame::ITextDrawer& text);
} // namespace Client::FrontEnd
