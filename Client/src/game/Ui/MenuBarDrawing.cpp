#include "Ui/MenuBarDrawing.h"

#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"
#include "Ui/Button.h"
#include "Ui/MenuBar.h"
#include "Ui/Widget.h"
#include "Assets/TextureSlots.h"

namespace Client::Ui
{
namespace
{
// 0x641000: the buttons, from server_menu_b_all (slot 0x10) and server_credit_b_all (0x11), and the deco.tga ornament
// (0x12).
constexpr Render::TextureSlot MenuSlot = Assets::TextureSlots::LoginMenuButton;
constexpr Render::TextureSlot CreditSlot = Assets::TextureSlots::LoginCreditButton;
constexpr Render::TextureSlot OrnamentSlot = Assets::TextureSlots::LoginDeco;
} // namespace

void DrawMenuBar(const MenuBarView& view, Render::SpriteBatch& sprites, const TextureSizes& sizes)
{
    const MenuBarLayout layout = LayoutMenuBarAt(view.left, view.top, view.width);
    sprites.SetBlend(Render::BlendMode::Alpha);
    sprites.Image(PixelImage(OrnamentSlot, layout.ornament, sizes(OrnamentSlot)));
    sprites.Image(ButtonImageOf(MenuSlot, layout.menu, view.menu.frame, sizes));
    sprites.Image(ButtonImageOf(CreditSlot, layout.credit, view.credit.frame, sizes));
}
} // namespace Client::Ui
