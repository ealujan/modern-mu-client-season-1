#pragma once

#include "Assets/TextureSets.h"
#include "Render/GuiDrawList.h"
#include "support/BarArt.h"
#include "support/CodedLetters.h"
#include "support/FakeTextureStore.h"
#include "support/GoldenDir.h"
#include "support/RecordingFrameTarget.h"
#include "Data/Textures/TextureSet.h"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>
#include <cstdint>
#include <optional>

// A scene test's frame with the GUI's flushes read as the sprites the ported windows drew (front end Task 4): each quad
// of a GuiFlush is a Quad event in the game's slot of its art (the texture sets name it), and each text a Text event of
// the letters it holds. The documents' window pieces keep the order they were drawn in.
namespace Client::Tests
{
// The art of the login's sets the documents draw, named by the game's slots.
[[nodiscard]] inline BarArt LoginDocumentsArt()
{
    std::vector<Data::Textures::TextureSetEntry> entries;
    for (const auto& set : {std::span<const Data::Textures::TextureSetEntry>(Assets::LoginTextureSet),
                            std::span<const Data::Textures::TextureSetEntry>(Assets::WindowTextureSet),
                            std::span<const Data::Textures::TextureSetEntry>(Assets::CreditIllustrationSets.front())})
        entries.insert(entries.end(), set.begin(), set.end());
    return BarArt(RepoDataDir(), entries);
}

// The same for the selection's sets (front end Task 6).
[[nodiscard]] inline BarArt SelectionDocumentsArt()
{
    std::vector<Data::Textures::TextureSetEntry> entries;
    for (const auto& set : {std::span<const Data::Textures::TextureSetEntry>(Assets::SelectionTextureSet),
                            std::span<const Data::Textures::TextureSetEntry>(Assets::WindowTextureSet)})
        entries.insert(entries.end(), set.begin(), set.end());
    return BarArt(RepoDataDir(), entries);
}

[[nodiscard]] inline std::vector<FrameEvent> GuiFlushesAsQuads(const std::vector<FrameEvent>& events,
                                                               const FakeTextureStore& store, const BarArt& art,
                                                               int letterWidth = CodedLetters::LetterWidth)
{
    std::vector<FrameEvent> read;
    for (const FrameEvent& event : events)
    {
        if (event.kind != FrameEvent::Kind::GuiFlush)
        {
            read.push_back(event);
            continue;
        }
        for (const RecordedGuiCommand& command : event.guiCommands)
        {
            if (command.command.texture && IsGuiText(*command.command.texture))
            {
                const std::optional<Data::Textures::LoadedTexture> found = store.Find(*command.command.texture);
                FrameEvent text;
                text.kind = FrameEvent::Kind::Text;
                text.text.text = found ? DecodedText(found->texture, letterWidth) : std::string{};
                read.push_back(std::move(text));
                continue;
            }
            const std::optional<std::uint16_t> slot =
                command.command.texture ? art.SlotOf(store, *command.command.texture) : std::nullopt;
            const std::size_t quads = command.indices.size() / 6;
            for (std::size_t quad = 0; quad < quads; ++quad)
            {
                FrameEvent sprite;
                sprite.kind = FrameEvent::Kind::Quad;
                if (slot)
                    sprite.texture = Render::TextureSlot{*slot};
                // The GUI list's y runs down as a negative number: the sprites' y up from the bottom is its opposite.
                for (std::size_t corner = 0; corner < sprite.vertices.size(); ++corner)
                {
                    const Render::GuiVertex& vertex = command.vertices[command.indices[quad * 6 + corner]];
                    sprite.vertices[corner].x = vertex.position.x + command.command.translation.x;
                    sprite.vertices[corner].y = -(vertex.position.y + command.command.translation.y);
                    sprite.vertices[corner].u = vertex.uv.x;
                    sprite.vertices[corner].v = vertex.uv.y;
                    // An untextured piece (a strip, a darkening) is only its color.
                    if (!command.command.texture)
                        sprite.vertices[corner].color = {vertex.color.r, vertex.color.g, vertex.color.b,
                                                         vertex.color.a};
                }
                read.push_back(std::move(sprite));
            }
        }
    }
    return read;
}
} // namespace Client::Tests
