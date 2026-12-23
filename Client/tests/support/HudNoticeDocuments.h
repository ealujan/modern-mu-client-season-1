#pragma once

#include "Core/PixelSize.h"
#include "Gui/HeroNoticeWindows.h"
#include "Gui/SkinFiles.h"
#include "Hud/HeroNoticesView.h"
#include "Render/CanvasTransform.h"
#include "Ui/SlidesView.h"
#include "support/BarArt.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/HudNoticeScenes.h"
#include "support/PortedBar.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The notices' and the banner's season1 documents on one host, and the ports that hand a HUD scene's views to them and
// draw them into the host's list where the port is called (chat Task 9).
namespace Client::Tests
{
// The atlases of the status icons.
inline constexpr std::array<std::uint16_t, 4> HudNoticeArtSlots{0x68e, 300, 299, 0x12a};

struct HudNoticeDocuments
{
    // `files` and `skin`: another skin than the repository's season1 (SkinDocuments).
    explicit HudNoticeDocuments(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                                std::string skin = std::string(Gui::Season1Skin))
        : documents(size, SkinDocuments::FakeLetters, files, std::move(skin))
    {
        windows = documents.OpenWindows<GameGui::HeroNoticeWindows>();
    }

    [[nodiscard]] bool Opened() const
    {
        return windows != nullptr;
    }

    // The documents in place of `scene`'s own ports. `drawn` and `pieces` hold what they drew in the last frame.
    void Install(HudScene& scene, const BarArt& art)
    {
        scene.heroNotices.show = [this, &scene, &art](Hud::HeroNoticeLayer layer, const Hud::HeroNoticesView& view)
        {
            NoteTheNoticeTexts(scene.tap, layer, view);
            if (layer == Hud::HeroNoticeLayer::Icons)
                Forget();
            const Render::CanvasTransform on = scene.sprites.ActiveCanvas();
            windows->Show(layer, view, scene.sprites.CurrentColor(), on);
            documents.list.ClearCommands();
            windows->Draw(layer, on, documents.list);
            Keep(art);
        };
        scene.heroNotices.iconBox = [this](int slot) { return windows->IconBox(slot); };
        scene.slides.show = [this, &scene, &art](const Ui::SlidesView& view)
        {
            NoteTheSlideTexts(scene.tap, view);
            const Render::CanvasTransform on = scene.sprites.ActiveCanvas();
            windows->ShowTheSlides(view, on);
            documents.list.ClearCommands();
            windows->DrawTheSlides(on, documents.list);
            Keep(art);
        };
    }

    void Forget()
    {
        drawn.clear();
        pieces.clear();
    }

    void Keep(const BarArt& art)
    {
        for (DrawnVertex& vertex : GuiVertices(documents.list, documents.store, art))
            drawn.push_back(std::move(vertex));
        for (GuiPiece& piece : PiecesOf(documents.list))
            pieces.push_back(std::move(piece));
    }

    SkinDocuments documents;
    std::unique_ptr<GameGui::HeroNoticeWindows> windows;
    std::vector<DrawnVertex> drawn;
    std::vector<GuiPiece> pieces;
};
} // namespace Client::Tests
