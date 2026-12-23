#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/CharacterWindows.h"
#include "Gui/InventoryWindows.h"
#include "Hud/CharacterView.h"
#include "Hud/InventoryView.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "support/GuiPieces.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <format>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The example skin's inventory and character window are open side by side: each has its frame, its title over the gold
// line and its cross at the same places from its own corner, so the two read as one set.
namespace Client::GameGui
{
namespace
{
using Kernel::LayoutBox;

// The art of a window's head and frame.
constexpr std::array<std::string_view, 4> SharedArt{"ventana.png", "ventana-borde.png", "raya.png", "cerrar.png"};
constexpr int BesideTheCharacter = 260;
constexpr std::string_view Title = "Titulo";
// The same word for the two titles, from the window's corner.
constexpr Box TitleRow{0.0f, 0.0f, 100.0f, 25.0f};

// What a window has at the places the two share.
struct Head
{
    // By SharedArt: where the document draws it, once each.
    std::array<std::vector<Box>, SharedArt.size()> art;
    std::vector<Box> title;
    LayoutBox close;
};

// The two windows of the example on one host, the inventory beside the character.
class SideWindows
{
public:
    explicit SideWindows(Core::PixelSize screen)
        : m_documents(screen, Tests::SkinDocuments::FakeLetters, nullptr, std::string(Example)),
          m_right(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right)), m_screen(screen),
          m_inventory(m_documents.OpenWindows<InventoryWindows>()),
          m_character(m_documents.OpenWindows<CharacterWindows>())
    {
        for (const std::string_view file : SharedArt)
            m_art.push_back(ExampleArtOf(ExampleRoot() / file).value_or(Data::Textures::Texture{}));
    }

    [[nodiscard]] bool Opened() const
    {
        return m_inventory != nullptr && m_character != nullptr;
    }

    [[nodiscard]] Head TheInventorys()
    {
        Hud::InventoryView view;
        view.neighborOpen = true;
        view.title = Title;
        view.closeShown = true;
        const Hud::InventoryPlace place = m_inventory->Place(view, m_right).value_or(Hud::InventoryPlace{});
        EXPECT_EQ(place.x, BesideTheCharacter);
        m_inventory->Show(Hud::InventoryLayer::Window, view, m_right);
        m_documents.list.ClearCommands();
        m_inventory->Draw(Hud::InventoryLayer::Window, m_right, m_documents.list);
        return HeadFrom({static_cast<float>(place.x), static_cast<float>(place.y)}, place.layout.close);
    }

    [[nodiscard]] Head TheCharacters()
    {
        Hud::CharacterView view;
        view.name = Title;
        const Kernel::CharacterLayout layout = m_character->Show(view, m_right).value_or(Kernel::CharacterLayout{});
        m_documents.list.ClearCommands();
        m_character->Draw(m_right, m_documents.list);
        return HeadFrom({static_cast<float>(layout.window.left), static_cast<float>(layout.window.top)}, layout.close);
    }

private:
    [[nodiscard]] Head HeadFrom(glm::vec2 corner, const LayoutBox& close) const
    {
        Head head{.art = {}, .title = {}, .close = close};
        for (const Tests::GuiPiece& drawn : Tests::PiecesOf(m_documents.list))
        {
            if (drawn.vertices.empty() || !drawn.command.texture.has_value())
                continue;
            const auto texture = m_documents.store.Find(*drawn.command.texture);
            const Box box = PieceOn(drawn, m_right, m_screen, corner).box;
            bool isShared = false;
            for (std::size_t file = 0; texture.has_value() && file < SharedArt.size(); ++file)
            {
                if (!IsOneOf(std::span(&m_art[file], 1), texture->texture))
                    continue;
                head.art[file].push_back(box);
                isShared = true;
            }
            if (!isShared && IsInside(box, TitleRow, 0.0f))
                head.title.push_back(box);
        }
        return head;
    }

    Tests::SkinDocuments m_documents;
    Render::CanvasTransform m_right;
    Core::PixelSize m_screen;
    std::unique_ptr<InventoryWindows> m_inventory;
    std::unique_ptr<CharacterWindows> m_character;
    std::vector<Data::Textures::Texture> m_art;
};

void ExpectTheSameHeadOn(Core::PixelSize screen)
{
    SideWindows windows(screen);
    ASSERT_TRUE(windows.Opened());

    const Head inventory = windows.TheInventorys();
    const Head character = windows.TheCharacters();

    const float margin = 2.0f * HalfAPixelOn(Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right));
    const auto expectTheSame =
        [margin](std::string_view what, const std::vector<Box>& one, const std::vector<Box>& other)
    {
        SCOPED_TRACE(what);
        ASSERT_EQ(one.size(), 1u);
        ASSERT_EQ(other.size(), 1u);
        EXPECT_TRUE(AreNear(one.front(), other.front(), margin))
            << ::testing::PrintToString(one.front()) << " and " << ::testing::PrintToString(other.front());
    };
    for (std::size_t file = 0; file < SharedArt.size(); ++file)
        expectTheSame(SharedArt[file], inventory.art[file], character.art[file]);
    expectTheSame("the title", inventory.title, character.title);
    EXPECT_EQ(inventory.close, character.close);
}

TEST(ExampleSideWindowsTest, TheInventoryAndTheCharacterShareTheirFrameTheirTitleAndTheirCross)
{
    for (const Core::PixelSize screen : {Core::PixelSize{1024, 768}, Core::PixelSize{1920, 1080}})
    {
        SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
        ExpectTheSameHeadOn(screen);
    }
    for (const int percent : {75, 150})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        ExpectTheSameHeadOn({1920, 1080});
    }
}
} // namespace
} // namespace Client::GameGui
