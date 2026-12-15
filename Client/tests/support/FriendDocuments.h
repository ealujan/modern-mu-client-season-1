#pragma once

#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Render/TextureSlot.h"
#include "Ui/GameHudContext.h"
#include "Ui/OldWindowDraw.h"
#include "Ui/OldWindows.h"
#include "Ui/UiCanvas.h"
#include <gtest/gtest.h>
#include <string>
#include "Gui/OldWindowDocuments.h"
#include "Render/CanvasTransform.h"
#include "support/BarArt.h"
#include "support/FriendScenes.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/SkinDocuments.h"
#include "Ui/LetterWindowsDraw.h"
#include "Ui/LetterWindowViews.h"
#include "Ui/OldWindowViewDrawing.h"
#include "Ui/OldWindowViews.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <vector>

// The old windows' season1 documents on one host, and the walk of the old windows with them as `show`, as the scene's
// stage does it (interface step 6, social Task 8). A kind whose document has not landed is shown by the temporary
// drawing, whose vertices go in the list in the order they were drawn.
namespace Client::Tests
{
// The slots the old windows' documents draw: the frame's art, the button, the scroll bar and the mail.
inline constexpr std::array<std::uint16_t, 11> FriendArtSlots{0x645, 0x646, 0x647, 0x648, 0x649, 0x64a,
                                                              0x64b, 0x64c, 0x64d, 0x64e, 0x64f};

struct FriendDocuments
{
    explicit FriendDocuments(Core::PixelSize size) : screen(size), documents(size)
    {
        windows = documents.OpenWindows<GameGui::OldWindowDocuments>();
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // What the scene's windows drew, in order: the documents' vertices and the temporary drawing's, each where it was
    // shown. `cuts` holds the vertex counts where a portrait was drawn, with the batch then.
    struct Drawn
    {
        std::vector<DrawnVertex> vertices;
        std::vector<PortraitCut> cuts;
        std::vector<std::size_t> cutAt;
    };

    // The old windows and the window list of `scene`, as the stage draws them.
    Drawn DrawTheWindows(FriendScene& scene, const BarArt& art)
    {
        Drawn drawn;
        std::size_t fromSprites = 0;
        const auto name = [&](std::optional<Render::TextureSlot> slot) { return art.NameOf(documents.store, slot); };
        const auto spriteName = [&](std::optional<Render::TextureSlot> slot)
        { return FriendTextureName(scene.store, slot); };
        const auto collect = [&]
        {
            // The stage flushes the GUI after each document, so the list holds one window's commands at a time.
            const std::vector<DrawnVertex> fromDocuments = VerticesOf(documents.list, name);
            drawn.vertices.insert(drawn.vertices.end(), fromDocuments.begin(), fromDocuments.end());
            if (pieces != nullptr)
            {
                std::vector<GuiPiece> shown = PiecesOf(documents.list);
                std::ranges::move(shown, std::back_inserter(*pieces));
            }
            documents.list.ClearCommands();
            const std::vector<DrawnVertex> fromTheBatch = VerticesOf(scene.sprites, spriteName);
            drawn.vertices.insert(drawn.vertices.end(), fromTheBatch.begin() + static_cast<std::ptrdiff_t>(fromSprites),
                                  fromTheBatch.end());
            fromSprites = fromTheBatch.size();
        };
        const Render::CanvasTransform hud = HudOf(screen);
        const auto show = [&](const Ui::OldWindowView& view)
        {
            if (GameGui::OldWindowDocuments::Draws(view.kind))
            {
                windows->Show(view, hud);
                windows->Draw(view.kind, hud, documents.list);
                Ui::LeaveTheBatchAfterTheWindow(scene.sprites, view);
            }
            else
            {
                Ui::DrawTheOldWindowView(scene.sprites, scene.text, view);
            }
            collect();
        };
        Ui::GameHudContext hudContext = FriendContextOf(scene);
        const Ui::HudCanvasScope canvasScope(hudContext, Render::Canvas::Hud);
        WithTheFriendDraw(scene,
                          [&](const Ui::OldWindowDrawContext& context, const Ui::OldWindowDrawView& view)
                          {
                              Ui::OldWindowDrawView walking = view;
                              walking.portrait = [&](Ui::OldPortraitPart& /*part*/) -> Core::Expected<void, std::string>
                              {
                                  drawn.cuts.push_back(PortraitCut{.vertices = 0, .handOff = HandOffOf(scene.sprites)});
                                  drawn.cutAt.push_back(drawn.vertices.size());
                                  return {};
                              };
                              ASSERT_TRUE(Ui::WalkTheOldWindows(scene.Manager(), context, walking, show).HasValue());
                              ASSERT_TRUE(Ui::WalkTheWindowList(scene.Manager(), context, walking, show).HasValue());
                          });
        return drawn;
    }

    // The bar's friends icons of `scene` after `frames` frames (the blink runs in each fill), the last one shown by its
    // document: the vertices it drew.
    std::vector<DrawnVertex> DrawTheIcons(FriendScene& scene, const BarArt& art, int frames)
    {
        Ui::GameHudContext hudContext = FriendContextOf(scene);
        const Ui::HudCanvasScope canvasScope(hudContext, Render::Canvas::Hud);
        Ui::FriendIconsView last;
        for (int frame = 0; frame < frames; ++frame)
            last = Ui::FillTheFriendIcons(scene.Manager());
        const Render::CanvasTransform hud = HudOf(screen);
        windows->ShowTheIcons(last, hud);
        windows->DrawTheIcons(hud, documents.list);
        return VerticesOf(documents.list,
                          [&](std::optional<Render::TextureSlot> slot) { return art.NameOf(documents.store, slot); });
    }

    // Where DrawTheWindows keeps each window's GUI pieces, in order, for a picture of the documents (null: not kept).
    std::vector<GuiPiece>* pieces = nullptr;
    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::OldWindowDocuments> windows;
};
} // namespace Client::Tests
