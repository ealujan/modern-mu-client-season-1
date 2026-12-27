#pragma once

#include "Assets/TextureSets.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Events/Crywolf/CrywolfView.h"
#include "Events/EventsState.h"
#include "Gui/CrywolfWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Session/RuntimeStates.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiScenes.h"
#include "support/NoticeScenes.h"
#include "support/SkinDocuments.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Crywolf's season1 documents on a host of their own, and what the recorded states hand them.
namespace Client::Tests
{
// The art the documents name, as the game's texture sets load it.
inline std::vector<Data::Textures::TextureSetEntry> CrywolfArt()
{
    std::vector<Data::Textures::TextureSetEntry> entries;
    for (const auto& set : {std::span<const Data::Textures::TextureSetEntry>(Assets::DamageTextureSet),
                            std::span<const Data::Textures::TextureSetEntry>(Assets::HudTextureSet),
                            std::span<const Data::Textures::TextureSetEntry>(Assets::CrywolfTextureSet)})
        entries.insert(entries.end(), set.begin(), set.end());
    return entries;
}

struct CrywolfRig
{
    explicit CrywolfRig(Core::PixelSize size, const Gui::ISkinFiles* files = nullptr,
                        std::string skinName = std::string(Gui::Season1Skin),
                        Render::Frame::RasterizerFactory letters = SkinDocuments::FakeLetters)
        : screen(size), documents(size, std::move(letters), files, std::move(skinName))
    {
        windows = documents.OpenWindows<GameGui::CrywolfWindows>(documents.log);
    }

    [[nodiscard]] Render::CanvasTransform Canvas() const
    {
        return Render::ScreenLayout::For(screen).Transform(Render::Canvas::Hud);
    }

    // The layer's view shown and drawn into the documents' list, as the scene's port does.
    bool Show(Events::Crywolf::CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views)
    {
        if (!windows->Show(layer, views, Canvas()))
            return false;
        windows->Draw(layer, Canvas(), documents.list);
        return true;
    }

    Core::PixelSize screen;
    SkinDocuments documents;
    std::unique_ptr<GameGui::CrywolfWindows> windows;
};

class HeldNoticeScene : public NoticeScene
{
public:
    using NoticeScene::SetUp;
    using NoticeScene::TearDown;
    void TestBody() override {}
};

struct ShownCrywolf
{
    std::string name{};
    // The state whose recorded quads it has: itself or its twin's.
    std::string recordedAs{};
    Events::Crywolf::CrywolfLayer layer = Events::Crywolf::CrywolfLayer::Interface;
    // False with nothing to show.
    bool shown = false;
    Events::Crywolf::CrywolfView state{};
    Events::Crywolf::CrywolfContractView contract{};
    BatchHandOff out{};
};

inline bool Show(CrywolfRig& rig, const ShownCrywolf& held)
{
    if (!held.shown)
        return true;
    if (held.layer == Events::Crywolf::CrywolfLayer::Contract)
        return rig.Show(held.layer, {.contract = &held.contract});
    return rig.Show(held.layer, {.state = &held.state});
}

// Every state of the two pieces, taken from a scene that is gone when the rigs open their hosts.
inline std::vector<ShownCrywolf> ShownCrywolfViews(Core::PixelSize screen)
{
    using Events::Crywolf::CrywolfLayer;
    std::vector<ShownCrywolf> shown;
    const auto scene = std::make_unique<HeldNoticeScene>();
    scene->SetUp();
    const auto states = NoticeStates();
    for (const NoticeState& state : states)
    {
        if (state.piece != NoticePiece::Crywolf && state.piece != NoticePiece::Contract)
            continue;
        ShownCrywolf held;
        held.name = state.name;
        held.recordedAs = state.name;
        for (std::string sameAs = state.sameAs; !sameAs.empty();)
        {
            held.recordedAs = sameAs;
            const auto twin =
                std::ranges::find_if(states, [&sameAs](const NoticeState& other) { return other.name == sameAs; });
            sameAs = twin == states.end() ? std::string() : twin->sameAs;
        }
        held.layer = state.piece == NoticePiece::Crywolf ? CrywolfLayer::Interface : CrywolfLayer::Contract;
        state.open(*scene);
        const Events::Crywolf::CrywolfPorts capture{
            .show = [&held](CrywolfLayer layer, const Events::Crywolf::CrywolfViews& views)
            {
                if (layer != held.layer)
                    return false;
                held.shown = true;
                if (views.state != nullptr)
                    held.state = *views.state;
                if (views.contract != nullptr)
                    held.contract = *views.contract;
                return false;
            }};
        Events::EventsState& events = scene->MutableWorld().States().events;
        const Events::Crywolf::CrywolfPorts* before = std::exchange(events.crywolfPorts, &capture);
        held.out = scene->DrawThePiece(state.piece, screen).out;
        events.crywolfPorts = before;
        shown.push_back(std::move(held));
    }
    scene->TearDown();
    return shown;
}

// The recorded cases of the two pieces, with their art named by its file.
inline std::vector<RecordedCase> RecordedCrywolf(const std::filesystem::path& folder, const BarArt& art)
{
    std::vector<RecordedCase> recorded = ReadRecordedCases(folder / "quads.txt");
    for (RecordedCase& one : recorded)
    {
        for (DrawnVertex& vertex : one.vertices)
        {
            constexpr std::string_view Slot = "slot ";
            if (vertex.texture.starts_with(Slot))
                vertex.texture = art.FileOf(static_cast<std::uint16_t>(std::stoi(vertex.texture.substr(Slot.size()))));
        }
    }
    return recorded;
}
} // namespace Client::Tests
