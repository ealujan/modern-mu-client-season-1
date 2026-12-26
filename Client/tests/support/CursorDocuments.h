#pragma once

#include "support/BarArt.h"
#include "Core/PixelSize.h"
#include "Gui/CursorWindow.h"
#include "Gui/MapBannerWindow.h"
#include "Gui/SkinFiles.h"
#include "Hud/MapBannerView.h"
#include "Render/CanvasTransform.h"
#include "Render/GuiDrawList.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Ui/CursorView.h"
#include "support/CursorArt.h"
#include "support/GuiParity.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
// The cursor's and the map banner's windows on a host of their own, and what they draw, the art named as the
// recordings name it.
struct CursorDocuments
{
    explicit CursorDocuments(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr,
                             std::string skin = std::string(Gui::Season1Skin))
        : skinned(screen, SkinDocuments::FakeLetters, files, std::move(skin))
    {
        if (skinned.host == nullptr)
            return;
        auto openedCursor = GameGui::OpenTheCursorWindow(*skinned.host);
        auto openedBanner = GameGui::OpenTheMapBannerWindow(*skinned.host);
        EXPECT_TRUE(openedCursor.HasValue()) << openedCursor.Error();
        EXPECT_TRUE(openedBanner.HasValue()) << openedBanner.Error();
        if (openedCursor.HasValue())
            cursor = std::move(openedCursor).Value();
        if (openedBanner.HasValue())
            banner = std::move(openedBanner).Value();
    }

    std::vector<DrawnVertex> Vertices()
    {
        return VerticesOf(skinned.list, [this](std::optional<Render::TextureSlot> slot)
                          { return CursorArtName(art, skinned.store, slot); });
    }

    std::vector<DrawnVertex> Draw(const Ui::CursorView& view, Core::PixelSize screen)
    {
        const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Projected);
        skinned.list.ClearCommands();
        cursor->Show(view, on);
        cursor->Draw(on, skinned.list);
        return Vertices();
    }

    // As DrawTheMapBannerWindow: a banner that is off is not drawn.
    std::vector<DrawnVertex> Draw(const Hud::MapBannerView& view, Core::PixelSize screen)
    {
        const Render::CanvasTransform on = Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
        skinned.list.ClearCommands();
        if (view.shown)
        {
            banner->Show(view, on);
            banner->Draw(on, skinned.list);
        }
        return Vertices();
    }

    BarArt art = CursorDocumentsArt();
    // Before the windows, which close on it.
    SkinDocuments skinned;
    std::unique_ptr<GameGui::CursorWindow> cursor;
    std::unique_ptr<GameGui::MapBannerWindow> banner;
};
} // namespace Client::Tests
