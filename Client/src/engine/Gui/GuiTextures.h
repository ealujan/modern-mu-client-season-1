#pragma once

#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "EngineApi.h"
#include "Gui/SkinFiles.h"
#include "Render/ITextureStore.h"
#include "Render/TextureSlot.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The GUI's textures in the GUI image slots (Render/TextureSlot.h): the art a document names in the game's Data folder
// or in its skin's folder and the pages RmlUi generates for its fonts. Each takes the first free slot and gives it back
// when released. A GUI text slot, premultiplied or straight, which season1's mu-text fills, is named "slot:<n>".
namespace Client::Gui
{
struct GuiTexture
{
    Render::TextureSlot slot;
    // The texture's own size, as uploaded: for an OZJ or OZT its power-of-2 buffer, the image at its top left, so a
    // document's texel rectangles are the original's.
    Core::PixelSize size;
};

// How the game samples the art of a Data path ("Interface/x.jpg", under Data/): its filter and wrap, or none for art it
// does not know. The host is given it by the game (GuiServices::artSampling), since engine/Gui reads no game table.
using ArtSamplingOf = std::function<std::optional<Data::Textures::Sampling>(std::string_view dataPath)>;

// A document's "Data/..." (any case) names a file of the game's Data folder, not one of the skin's; so does
// "straight:Data/...", the same file as the ported 2D draws it (GuiTextures::Load).
[[nodiscard]] bool IsDataSource(std::string_view source);

// "skins/<skin>/<file>" (exactly "skins/": a skin's files are case-sensitive) names a file of the skin files: a skin's
// own art (GuiTextures::Load).
[[nodiscard]] bool IsSkinSource(std::string_view source);

// "straight:<source>", the source that asks for `source`'s art without premultiplying it.
[[nodiscard]] std::string StraightSource(std::string_view source);

// Whether `source` starts with "straight:" in any case of its letters: the name GuiTextures gives, case-sensitively, to
// the art a mode asks for, which a document does not write (the elements refuse it).
[[nodiscard]] bool IsStraightSource(std::string_view source);

// "slot:<n>", the source that names GUI text slot `slot` (GuiTextures::Load).
[[nodiscard]] std::string SlotSource(Render::TextureSlot slot);

// "game:<n>", the source that names slot `slot` of the textures the game paints itself (the guild marks, the mark
// editor's colors and the alliance marks, Render::FirstGuildMarkTextureSlot on) (GuiTextures::Load).
[[nodiscard]] ENGINE_API std::string GameSource(Render::TextureSlot slot);

// An RGBA texture's colors multiplied by its alpha, rounded: RmlUi's convention, which the GUI blends with.
void Premultiply(Data::Textures::Texture& texture);

class ENGINE_API GuiTextures
{
public:
    // `artSampling`: how "straight:" art is sampled (Load); without it, or for art it does not know, Nearest and
    // clamped.
    GuiTextures(Render::ITextureStore& store, std::filesystem::path dataRoot, const ISkinFiles& skins, Core::Log& log,
                ArtSamplingOf artSampling = {});
    // Releases the slots still handed out.
    ~GuiTextures();
    GuiTextures(const GuiTextures&) = delete;
    GuiTextures& operator=(const GuiTextures&) = delete;
    GuiTextures(GuiTextures&&) = delete;
    GuiTextures& operator=(GuiTextures&&) = delete;

    // "Data/Interface/x.jpg" is the Data folder's Interface\x.OZJ and "x.tga" its OZT
    // (Data::Textures::TextureLoaderOf). An OZT's colors are multiplied by its alpha, as RmlUi blends, and the art is
    // sampled Nearest and repeated, so a decorator's `repeat` tiles it. None, with the reason in the log, if the source
    // is not under Data/, cannot be read, or no slot is free.
    //
    // "straight:Data/..." is the same art with the file's colors, sampled as the game's texture sets sample it
    // (`artSampling`: the credits' illustrations are LinearClamp, the Esc window's stone NearestRepeat...), and Nearest
    // and clamped, as the art of the bar is (NearestClamp), when it does not know the file: what the GUI's ported 2D
    // blends draw (Render::GuiBlend).
    //
    // "skins/<skin>/<file>.png" (any case of ".png") is a skin's own art, read through the skin files and decoded as
    // Data::Textures::DecodePng does: its own size, its colors multiplied by its alpha, sampled Linear and clamped, so
    // a document scales it smoothly. Another extension is an error in the log and no texture.
    //
    // "slot:<n>" is GUI text slot n as mu-text's cache filled it: nothing is loaded, Release leaves it, and its size is
    // the text box's (256 × 32). None, with the reason in the log, for a slot outside the GUI text slots.
    //
    // "game:<n>" (or "straight:game:<n>", the same) is slot n of the textures the game paints, from the first guild
    // mark to the last alliance mark: nothing is loaded, Release leaves it, and its size is the game's 8 × 8. Its
    // pixels are the game's own, straight, so a document draws them with a mode. None, with the reason in the log, for
    // a slot outside that range.
    [[nodiscard]] std::optional<GuiTexture> Load(std::string_view source);
    // `size.width` × `size.height` RGBA pixels, row by row from the top, uploaded as given: premultiplied for RmlUi's
    // font pages and for mu-text without a mode, straight for a text with one (the caller's blend says which). Sampled
    // with `filter`: RmlUi's font pages are Linear; letters rasterized at whole pixels (mu-text's) ask for Nearest, as
    // the game's text does.
    [[nodiscard]] std::optional<GuiTexture> Generate(std::span<const std::uint8_t> rgba, Core::PixelSize size,
                                                     Data::Textures::Filter filter = Data::Textures::Filter::Linear);
    // A slot this did not hand out does nothing.
    void Release(Render::TextureSlot slot);
    // A number that changes when the file Load reads for `source` does (its last write, in the file clock's own ticks;
    // the skin files' stamp for a skin's art); none for a source that is not a file of the Data folder or the skins.
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view source) const;

private:
    [[nodiscard]] Data::Textures::Sampling StraightSampling(std::string_view path) const;
    [[nodiscard]] std::optional<GuiTexture> GameSlot(std::string_view source);
    [[nodiscard]] std::optional<GuiTexture> TextSlot(std::string_view source);
    [[nodiscard]] std::optional<GuiTexture> SkinArt(std::string_view source);
    [[nodiscard]] std::optional<GuiTexture> Upload(Data::Textures::LoadedTexture texture, std::string_view what);
    [[nodiscard]] std::optional<std::size_t> FreeIndex() const;

    Render::ITextureStore& m_store;
    std::filesystem::path m_dataRoot;
    const ISkinFiles& m_skins;
    Core::Log& m_log;
    ArtSamplingOf m_artSampling;
    // One per GUI image slot, true while handed out.
    std::vector<bool> m_used;
};
} // namespace Client::Gui
