#pragma once

#include "support/GuiScenes.h"
#include "Core/PixelSize.h"
#include "Events/EventNoticeView.h"
#include "Gui/EventNotices.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "support/NoticeScenes.h"
#include "support/SkinDocuments.h"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The event notices' season1 documents on a host of their own, and what the recorded states hand them.
namespace Client::Tests
{
// The art the documents name (ok, ok2, Message_box1 and 2), as the game's texture sets load it.
inline constexpr std::array<std::uint16_t, 4> NoticeArtSlots{0xf1, 0xf2, 0xfb, 0xfc};

struct NoticeRig
{
    explicit NoticeRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                       std::string skinName = std::string(Gui::Season1Skin),
                       Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : screen(size), documents(size, std::move(letters), files, std::move(skinName))
    {
        windows = documents.OpenWindows<GameGui::EventNotices>();
    }

    [[nodiscard]] Render::CanvasTransform Canvas(Events::NoticeLayer layer) const
    {
        return Render::ScreenLayout::For(screen).Transform(
            layer == Events::NoticeLayer::Countdown ? Render::Canvas::Left : Render::Canvas::Hud);
    }

    // The layer's view shown and drawn into the documents' list, as the scene's port does.
    bool Show(Events::NoticeLayer layer, const Events::NoticeViews& views)
    {
        if (!windows->Show(layer, views, Canvas(layer)))
            return false;
        windows->Draw(layer, Canvas(layer), documents.list);
        return true;
    }

    void Show(const HeldNoticeViews& held)
    {
        for (const Events::NoticeLayer layer : held.layers)
            static_cast<void>(Show(layer, ViewsOf(held, layer)));
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::EventNotices> windows;
};

class HeldNoticeScene : public NoticeScene
{
public:
    using NoticeScene::SetUp;
    using NoticeScene::TearDown;
    void TestBody() override {}
};

struct ShownNotice
{
    std::string name{};
    NoticeDrawn drawn{};
};

// Every state a notice document draws, taken from a scene that is gone when the rigs open their hosts.
inline std::vector<ShownNotice> ShownNoticeViews(Core::PixelSize screen)
{
    std::vector<ShownNotice> shown;
    const auto scene = std::make_unique<HeldNoticeScene>();
    scene->SetUp();
    for (const NoticeState& state : NoticeStates())
    {
        if (state.piece != NoticePiece::EventObject && state.piece != NoticePiece::Time)
            continue;
        state.open(*scene);
        shown.push_back({.name = state.name, .drawn = scene->DrawThePiece(state.piece, screen)});
    }
    scene->TearDown();
    return shown;
}
} // namespace Client::Tests
