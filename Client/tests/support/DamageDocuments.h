#pragma once

#include "Assets/TextureSets.h"
#include "Combat/DamageView.h"
#include "Core/PixelSize.h"
#include "Gui/DamageWindow.h"
#include "Gui/SkinFiles.h"
#include "Render/TextureSlot.h"
#include "support/BarArt.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_int4.hpp>

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Client::Tests
{
// The numbers' window on a host of its own, and what it draws with the art named by its file.
struct DamageDocuments
{
    explicit DamageDocuments(Core::PixelSize screen, std::string skin = std::string(Gui::Season1Skin))
        : skinned(screen, SkinDocuments::FakeLetters, nullptr, std::move(skin))
    {
        if (skinned.host == nullptr)
            return;
        auto opened = GameGui::OpenTheDamageWindow(*skinned.host);
        EXPECT_TRUE(opened.HasValue()) << opened.Error();
        if (opened.HasValue())
            window = std::move(opened).Value();
    }

    void Show(const Combat::DamageView& view, const glm::ivec4& viewport)
    {
        skinned.list.ClearCommands();
        GameGui::DrawTheDamageWindow(*window, view, viewport, skinned.screenOf, skinned.list);
    }

    std::vector<DrawnVertex> Draw(const Combat::DamageView& view, const glm::ivec4& viewport)
    {
        Show(view, viewport);
        return VerticesOf(skinned.list,
                          [this](std::optional<Render::TextureSlot> slot) { return art.NameOf(skinned.store, slot); });
    }

    BarArt art{RepoDataDir(), Assets::DamageTextureSet};
    // Before the window, which closes on it.
    SkinDocuments skinned;
    std::unique_ptr<GameGui::DamageWindow> window;
};
} // namespace Client::Tests
