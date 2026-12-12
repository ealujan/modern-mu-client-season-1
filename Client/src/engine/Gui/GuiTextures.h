#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "EngineApi.h"
#include "Render/ITextureStore.h"
#include "Render/TextureSlot.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

// The GUI's textures in the GUI image slots (Render/TextureSlot.h): the art a document names in the game's Data folder
// and the pages RmlUi generates for its fonts. Each takes the first free slot and gives it back when released.
namespace Client::Gui
{
struct GuiTexture
{
    Render::TextureSlot slot;
    // The texture's own size, as uploaded: for an OZJ or OZT its power-of-2 buffer, the image at its top left, so a
    // document's texel rectangles are the original's.
    Core::PixelSize size;
};

// A document's "Data/..." (any case) names a file of the game's Data folder, not one of the skin's.
[[nodiscard]] bool IsDataSource(std::string_view source);

class ENGINE_API GuiTextures
{
public:
    GuiTextures(Render::ITextureStore& store, std::filesystem::path dataRoot, Core::Log& log);
    // Releases the slots still handed out.
    ~GuiTextures();
    GuiTextures(const GuiTextures&) = delete;
    GuiTextures& operator=(const GuiTextures&) = delete;
    GuiTextures(GuiTextures&&) = delete;
    GuiTextures& operator=(GuiTextures&&) = delete;

    // "Data/Interface/x.jpg" is the Data folder's Interface\x.OZJ and "x.tga" its OZT
    // (Data::Textures::TextureLoaderOf). An OZT's colors are multiplied by its alpha, as RmlUi blends. None, with the
    // reason in the log, if the source is not under Data/, cannot be read, or no slot is free.
    [[nodiscard]] std::optional<GuiTexture> Load(std::string_view source);
    // `size.width` × `size.height` premultiplied RGBA pixels, row by row from the top.
    [[nodiscard]] std::optional<GuiTexture> Generate(std::span<const std::uint8_t> rgba, Core::PixelSize size);
    // A slot this did not hand out does nothing.
    void Release(Render::TextureSlot slot);

private:
    [[nodiscard]] std::optional<GuiTexture> Upload(Data::Textures::LoadedTexture texture, std::string_view what);
    [[nodiscard]] std::optional<std::size_t> FreeIndex() const;

    Render::ITextureStore& m_store;
    std::filesystem::path m_dataRoot;
    Core::Log& m_log;
    // One per GUI image slot, true while handed out.
    std::vector<bool> m_used;
};
} // namespace Client::Gui
