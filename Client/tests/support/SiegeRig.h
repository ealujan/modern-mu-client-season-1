#pragma once

#include "CastleSiege/SiegeView.h"
#include "Core/PixelSize.h"
#include "Gui/SiegeDocuments.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "support/GuiScenes.h"
#include "support/SiegeScenes.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The castle battle's season1 documents on a host of their own, and what the recorded states hand them.
namespace Client::Tests
{
// The art the documents name, as the game's texture sets load it.
inline constexpr std::array<std::uint16_t, 24> SiegeArtSlots{0x01,  0x104, 0x105, 0xf0,  0x115, 0x116, 0x117, 0x118,
                                                             0x12b, 0x649, 0x65f, 0x665, 0x666, 0x669, 0x6a3, 0x69d,
                                                             0x69f, 0x6a0, 0x6a1, 0x6a2, 0x6a4, 0x6a5, 0x6a6, 0x6a7};

// The recordings name the minimap's map by its slot, which had no set then.
inline constexpr std::string_view RecordedMapName = "slot 1693";
inline constexpr std::uint16_t SiegeMapSlot = 0x69d;

struct SiegeRig
{
    explicit SiegeRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                      std::string skinName = std::string(Gui::Season1Skin),
                      Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : screen(size), documents(size, std::move(letters), files, std::move(skinName))
    {
        windows = documents.OpenWindows<GameGui::SiegeDocuments>(documents.log);
    }

    [[nodiscard]] Render::CanvasTransform Canvas(CastleSiege::SiegeLayer layer) const
    {
        using CastleSiege::SiegeLayer;
        const bool right = layer == SiegeLayer::Weapon || layer == SiegeLayer::Gate || layer == SiegeLayer::Panel;
        const Render::Canvas canvas = right                                ? Render::Canvas::Right
                                      : layer == SiegeLayer::SwitchHolders ? Render::Canvas::Left
                                                                           : Render::Canvas::Hud;
        return Render::ScreenLayout::For(screen).Transform(canvas);
    }

    // The layer's view shown and drawn into the documents' list, as the scene's port does.
    bool Show(CastleSiege::SiegeLayer layer, const CastleSiege::SiegeViews& views)
    {
        if (!windows->Show(layer, views, Canvas(layer)))
            return false;
        windows->Draw(layer, Canvas(layer), documents.list);
        return true;
    }

    void Show(const HeldSiegeViews& held)
    {
        for (const CastleSiege::SiegeLayer layer : held.layers)
            static_cast<void>(Show(layer, ViewsOf(held, layer)));
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::SiegeDocuments> windows;
};

class HeldSiegeScene : public SiegeScene
{
public:
    using SiegeScene::SetUp;
    using SiegeScene::TearDown;
    void TestBody() override {}
};

struct ShownSiege
{
    std::string name{};
    SiegeDrawn drawn{};
};

// Every state a document draws, taken from a scene that is gone when the rigs open their hosts.
inline std::vector<ShownSiege> ShownSiegeViews(Core::PixelSize screen)
{
    std::vector<ShownSiege> shown;
    const auto scene = std::make_unique<HeldSiegeScene>();
    scene->SetUp();
    for (const SiegeState& state : SiegeStates())
    {
        state.open(*scene);
        shown.push_back({.name = state.name, .drawn = scene->DrawThePiece(state.piece, screen)});
    }
    scene->TearDown();
    return shown;
}
} // namespace Client::Tests
