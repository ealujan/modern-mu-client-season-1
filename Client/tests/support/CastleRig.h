#pragma once

#include "CastleSiege/CastleWindowView.h"
#include "Core/PixelSize.h"
#include "Gui/CastleDocuments.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "support/CastleScenes.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/SkinDocuments.h"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The castle windows' season1 documents on a host, and the ports that hand the HUD's views to them and draw them into
// the host's list, at the point of the frame where the HUD calls them (events Task 9).
namespace Client::Tests
{
// The art the documents draw: the window's two backgrounds, the close button, the tabs' and buttons' art, the list's
// scroll bar (also Senior's tax arrows), the checkbox's check and the cursor the hunting ground's arrows are drawn
// with; Senior's plan, its gates and statues, its separator and its craft's cells.
inline constexpr std::array<std::uint16_t, 15> CastleArtSlots{0x104, 0x105, 0x118, 0x646, 0x649, 0x64a, 0x09, 0x660,
                                                              0x661, 0x662, 0x663, 0x664, 0x115, 0x116, 0x117};

struct CastleWindowsRig
{
    explicit CastleWindowsRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                              std::string skinName = std::string(Gui::Season1Skin),
                              Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : screen(size), documents(size, std::move(letters), files, std::move(skinName))
    {
        windows = documents.OpenWindows<GameGui::CastleDocuments>(documents.log);
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Right);
    }

    [[nodiscard]] CastleSiege::CastlePorts Ports()
    {
        using CastleSiege::CastleLayer;
        using CastleSiege::CastleViews;
        return CastleSiege::CastlePorts{.place = [this](CastleLayer layer, const CastleViews& views)
                                        { windows->Place(layer, views, Canvas()); },
                                        .zone = [this](CastleLayer layer, std::string_view zone, int index)
                                        { return windows->Zone(layer, zone, index); },
                                        .show =
                                            [this](CastleLayer layer, const CastleViews& views)
                                        {
                                            if (!windows->Show(layer, views, Canvas()))
                                                return false;
                                            windows->Draw(layer, Canvas(), documents.list);
                                            return true;
                                        }};
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::CastleDocuments> windows;
};

// What the HUD's turn hands the documents' port for a state, and the batch it leaves.
struct ShownCastle
{
    std::string name{};
    CastleSiege::CastleLayer layer{};
    CastleSiege::CastleRegistrationView registration{};
    CastleSiege::CastleHuntView hunt{};
    CastleSiege::CastleSeniorView senior{};
    BatchHandOff out{};
};

class HeldCastleScene : public CastleScene
{
public:
    using CastleScene::SetUp;
    using CastleScene::TearDown;
    void TestBody() override {}
};

// The states' views, taken from a scene that is gone when the rigs open their hosts.
inline std::vector<ShownCastle> ShownCastleViews(Core::PixelSize screen,
                                                 std::span<const CastleState> states = CastleStates())
{
    std::vector<ShownCastle> shown;
    HeldCastleScene scene;
    scene.SetUp();
    if (::testing::Test::HasFatalFailure())
        return shown;
    for (const CastleState& state : states)
    {
        state.open(scene);
        ShownCastle one{.name = state.name};
        bool taken = false;
        CastleSiege::CastlePorts ports;
        ports.show = [&one, &taken](CastleSiege::CastleLayer layer, const CastleSiege::CastleViews& views)
        {
            one.layer = layer;
            if (views.registration != nullptr)
                one.registration = *views.registration;
            if (views.hunt != nullptr)
                one.hunt = *views.hunt;
            if (views.senior != nullptr)
                one.senior = *views.senior;
            taken = true;
            return true;
        };
        const CastleDrawn drawn = scene.DrawThePiece(screen, &ports);
        EXPECT_TRUE(drawn.vertices.empty()) << state.name;
        one.out = drawn.out;
        if (taken)
            shown.push_back(std::move(one));
    }
    scene.TearDown();
    return shown;
}

inline CastleSiege::CastleViews ViewsOf(const ShownCastle& state)
{
    if (state.layer == CastleSiege::CastleLayer::Registration)
        return {.registration = &state.registration};
    if (state.layer == CastleSiege::CastleLayer::Senior)
        return {.senior = &state.senior};
    return {.hunt = &state.hunt};
}
} // namespace Client::Tests
