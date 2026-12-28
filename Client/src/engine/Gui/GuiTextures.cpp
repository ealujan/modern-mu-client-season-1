#include "Gui/GuiTextures.h"

#include "Core/Ascii.h"
#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/DataPath.h"
#include "Data/Textures/PngImage.h"
#include "Data/Textures/Sampling.h"
#include "Data/Textures/Texture.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/SkinFiles.h"
#include "Render/ITextureStore.h"
#include "Render/Text/TextBox.h"
#include "Render/TextureSlot.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Gui
{
namespace
{
using Data::Textures::Filter;
using Data::Textures::Sampling;
using Data::Textures::Wrap;

constexpr std::string_view DataPrefix = "Data/";
constexpr std::string_view StraightPrefix = "straight:";
constexpr std::string_view SlotPrefix = "slot:";
constexpr std::string_view SkinsPrefix = "skins/";
constexpr std::string_view PngExtension = ".png";
constexpr std::string_view GamePrefix = "game:";
constexpr std::uint32_t MaxChannel = 255;
// The original's interface art, texel for texel (its table loads it with GL_NEAREST); repeating, so a decorator's
// `repeat` tiles it.
constexpr Sampling ArtSampling{Filter::Nearest, Wrap::Repeat};
// As game/Assets/TextureSets.h loads the Interface entries the ported 2D draws the bar with (NearestClamp), for the art
// the game's sampling does not know.
constexpr Sampling StraightArtSampling{Filter::Nearest, Wrap::Clamp};
// A skin's art scales smoothly, as a document with the common elements expects, and does not repeat.
constexpr Sampling SkinArtSampling{Filter::Linear, Wrap::Clamp};
// RmlUi's font pages and mu-text's letters are drawn at the pixels they were rasterized for.
constexpr Wrap GeneratedWrap = Wrap::Clamp;

std::uint8_t Premultiplied(std::uint8_t channel, std::uint8_t alpha)
{
    return static_cast<std::uint8_t>((std::uint32_t{channel} * alpha + MaxChannel / 2) / MaxChannel);
}

Render::TextureSlot SlotAt(std::size_t index)
{
    return Render::TextureSlot{static_cast<std::uint16_t>(Render::FirstGuiImageTextureSlot.value + index)};
}

bool InRange(std::uint16_t slot, Render::TextureSlot first, std::size_t count)
{
    return slot >= first.value && slot < first.value + count;
}

// `source`'s number after its prefix, if it is a whole one.
std::optional<std::uint16_t> NumberAfter(std::string_view source, std::string_view prefix)
{
    const std::string_view number = source.substr(prefix.size());
    std::uint16_t value = 0;
    const auto [end, error] = std::from_chars(number.data(), number.data() + number.size(), value);
    if (error != std::errc{} || end != number.data() + number.size())
    {
        return std::nullopt;
    }
    return value;
}

// "slot:<n>"'s n, if it is a GUI text slot, premultiplied or straight.
std::optional<Render::TextureSlot> TextSlotOf(std::string_view source)
{
    const std::optional<std::uint16_t> number = NumberAfter(source, SlotPrefix);
    if (!number.has_value())
    {
        return std::nullopt;
    }
    const std::uint16_t slot = *number;
    if (!(InRange(slot, Render::FirstGuiTextTextureSlot, Render::GuiTextTextureSlotCount) ||
          InRange(slot, Render::FirstGuiStraightTextTextureSlot, Render::GuiStraightTextTextureSlotCount) ||
          InRange(slot, Render::FirstGuiLabelTextTextureSlot, Render::GuiLabelTextTextureSlotCount)))
    {
        return std::nullopt;
    }
    return Render::TextureSlot{slot};
}

// "game:<n>"'s n, if it is a slot the game paints.
std::optional<Render::TextureSlot> GameSlotOf(std::string_view source)
{
    const std::optional<std::uint16_t> number = NumberAfter(source, GamePrefix);
    if (!number.has_value() ||
        !InRange(*number, Render::FirstGuildMarkTextureSlot, Render::GamePaintedTextureSlotCount))
    {
        return std::nullopt;
    }
    return Render::TextureSlot{*number};
}

// The source without "straight:".
std::string_view WithoutStraight(std::string_view source)
{
    return source.starts_with(StraightPrefix) ? source.substr(StraightPrefix.size()) : source;
}
} // namespace

bool IsDataSource(std::string_view source)
{
    const std::string_view data = WithoutStraight(source);
    return data.size() > DataPrefix.size() &&
           Core::EqualsIgnoringAsciiCase(data.substr(0, DataPrefix.size()), DataPrefix);
}

bool IsSkinSource(std::string_view source)
{
    return source.size() > SkinsPrefix.size() && source.starts_with(SkinsPrefix);
}

bool IsStraightSource(std::string_view source)
{
    return source.size() >= StraightPrefix.size() &&
           Core::EqualsIgnoringAsciiCase(source.substr(0, StraightPrefix.size()), StraightPrefix);
}

std::string StraightSource(std::string_view source)
{
    return std::string(StraightPrefix) + std::string(source);
}

std::string SlotSource(Render::TextureSlot slot)
{
    return std::string(SlotPrefix) + std::to_string(slot.value);
}

std::string GameSource(Render::TextureSlot slot)
{
    return std::string(GamePrefix) + std::to_string(slot.value);
}

void Premultiply(Data::Textures::Texture& texture)
{
    constexpr std::size_t Alpha = 3;
    for (std::size_t pixel = 0; pixel + Alpha < texture.pixels.size(); pixel += Alpha + 1)
    {
        const std::uint8_t alpha = texture.pixels[pixel + Alpha];
        for (std::size_t channel = 0; channel < Alpha; ++channel)
        {
            texture.pixels[pixel + channel] = Premultiplied(texture.pixels[pixel + channel], alpha);
        }
    }
}

GuiTextures::GuiTextures(Render::ITextureStore& store, std::filesystem::path dataRoot, const ISkinFiles& skins,
                         Core::Log& log, ArtSamplingOf artSampling)
    : m_store(store), m_dataRoot(std::move(dataRoot)), m_skins(skins), m_log(log),
      m_artSampling(std::move(artSampling)), m_used(Render::GuiImageTextureSlotCount, false)
{
}

GuiTextures::~GuiTextures()
{
    for (std::size_t index = 0; index < m_used.size(); ++index)
    {
        if (m_used[index])
        {
            m_store.Release(SlotAt(index));
        }
    }
}

Data::Textures::Sampling GuiTextures::StraightSampling(std::string_view path) const
{
    const std::optional<Data::Textures::Sampling> known = m_artSampling ? m_artSampling(path) : std::nullopt;
    return known.value_or(StraightArtSampling);
}

std::optional<GuiTexture> GuiTextures::Load(std::string_view source)
{
    if (source.starts_with(SlotPrefix))
    {
        return TextSlot(source);
    }
    if (IsSkinSource(source))
    {
        return SkinArt(source);
    }
    if (WithoutStraight(source).starts_with(GamePrefix))
    {
        return GameSlot(WithoutStraight(source));
    }
    if (!IsDataSource(source))
    {
        m_log.Error("GUI texture {}: only the Data folder's and the skins' art is read", source);
        return std::nullopt;
    }
    const bool straight = source.starts_with(StraightPrefix);
    const std::string_view path = WithoutStraight(source).substr(DataPrefix.size());
    const Data::Textures::TextureSetEntry entry{.path = path,
                                                .sampling = straight ? StraightSampling(path) : ArtSampling};
    Core::Expected<std::vector<Data::Textures::LoadedTexture>, Data::Textures::TextureSetError> loaded =
        Data::Textures::LoadTextureSet(m_dataRoot, std::span(&entry, 1));
    if (!loaded.HasValue())
    {
        m_log.Error("GUI texture {}: {}", source, Data::Textures::Describe(loaded.Error()));
        return std::nullopt;
    }
    Data::Textures::LoadedTexture texture = std::move(loaded.Value().front());
    if (!straight && texture.texture.format == Data::Textures::PixelFormat::Rgba)
    {
        Premultiply(texture.texture);
    }
    return Upload(std::move(texture), source);
}

std::optional<GuiTexture> GuiTextures::Generate(std::span<const std::uint8_t> rgba, Core::PixelSize size,
                                                Data::Textures::Filter filter)
{
    Data::Textures::Texture texture{.width = size.width,
                                    .height = size.height,
                                    .textureWidth = size.width,
                                    .textureHeight = size.height,
                                    .format = Data::Textures::PixelFormat::Rgba,
                                    .pixels = std::vector<std::uint8_t>(rgba.begin(), rgba.end())};
    return Upload(Data::Textures::LoadedTexture{.sampling = {filter, GeneratedWrap}, .texture = std::move(texture)},
                  "generated by RmlUi");
}

void GuiTextures::Release(Render::TextureSlot slot)
{
    if (slot.value < Render::FirstGuiImageTextureSlot.value)
    {
        return;
    }
    const auto index = static_cast<std::size_t>(slot.value - Render::FirstGuiImageTextureSlot.value);
    if (index >= m_used.size() || !m_used[index])
    {
        return;
    }
    m_used[index] = false;
    m_store.Release(slot);
}

std::optional<std::int64_t> GuiTextures::Stamp(std::string_view source) const
{
    if (IsSkinSource(source))
    {
        return m_skins.Stamp(source);
    }
    if (!IsDataSource(source))
    {
        return std::nullopt;
    }
    const std::string_view path = WithoutStraight(source).substr(DataPrefix.size());
    const std::optional<Data::Textures::TextureLoader> loader = Data::Textures::TextureLoaderOf(path);
    if (!loader.has_value())
    {
        return std::nullopt;
    }
    std::error_code error;
    const std::optional<std::filesystem::path> file =
        Data::ResolveDataPath(m_dataRoot, Data::Textures::TextureFileName(path, *loader), error);
    if (!file.has_value())
    {
        return std::nullopt;
    }
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(*file, error);
    if (error)
    {
        return std::nullopt;
    }
    return written.time_since_epoch().count();
}

std::optional<GuiTexture> GuiTextures::SkinArt(std::string_view source)
{
    const bool png = source.size() > PngExtension.size() &&
                     Core::EqualsIgnoringAsciiCase(source.substr(source.size() - PngExtension.size()), PngExtension);
    if (!png)
    {
        m_log.Error("GUI texture {}: a skin's art is PNG", source);
        return std::nullopt;
    }
    const std::optional<std::string> file = m_skins.Read(source);
    if (!file.has_value())
    {
        m_log.Error("GUI texture {}: the skin's file cannot be read", source);
        return std::nullopt;
    }
    Core::Expected<Data::Textures::Texture, std::string> decoded =
        Data::Textures::DecodePng(std::as_bytes(std::span(file->data(), file->size())));
    if (!decoded.HasValue())
    {
        m_log.Error("GUI texture {}: {}", source, decoded.Error());
        return std::nullopt;
    }
    Premultiply(decoded.Value());
    return Upload(Data::Textures::LoadedTexture{.sampling = SkinArtSampling, .texture = std::move(decoded).Value()},
                  source);
}

std::optional<GuiTexture> GuiTextures::GameSlot(std::string_view source)
{
    const std::optional<Render::TextureSlot> slot = GameSlotOf(source);
    if (!slot.has_value())
    {
        m_log.Error("GUI texture {}: not one of the {} slots the game paints", source,
                    Render::GamePaintedTextureSlotCount);
        return std::nullopt;
    }
    return GuiTexture{.slot = *slot, .size = {Render::GamePaintedTextureSide, Render::GamePaintedTextureSide}};
}

std::optional<GuiTexture> GuiTextures::TextSlot(std::string_view source)
{
    const std::optional<Render::TextureSlot> slot = TextSlotOf(source);
    if (!slot.has_value())
    {
        m_log.Error("GUI texture {}: not one of the {} GUI text slots", source,
                    Render::GuiTextTextureSlotCount + Render::GuiStraightTextTextureSlotCount +
                        Render::GuiLabelTextTextureSlotCount);
        return std::nullopt;
    }
    return GuiTexture{.slot = *slot, .size = {Render::Text::TextBoxWidth, Render::Text::TextBoxHeight}};
}

std::optional<GuiTexture> GuiTextures::Upload(Data::Textures::LoadedTexture texture, std::string_view what)
{
    const std::optional<std::size_t> index = FreeIndex();
    if (!index.has_value())
    {
        m_log.Error("GUI texture {}: the {} GUI image slots are all in use", what, m_used.size());
        return std::nullopt;
    }
    texture.slot = SlotAt(*index).value;
    const Core::Expected<void, std::string> stored = m_store.Load(std::span(&texture, 1));
    if (!stored.HasValue())
    {
        m_log.Error("GUI texture {}: {}", what, stored.Error());
        return std::nullopt;
    }
    m_used[*index] = true;
    return GuiTexture{.slot = SlotAt(*index), .size = {texture.texture.textureWidth, texture.texture.textureHeight}};
}

std::optional<std::size_t> GuiTextures::FreeIndex() const
{
    for (std::size_t index = 0; index < m_used.size(); ++index)
    {
        if (!m_used[index])
        {
            return index;
        }
    }
    return std::nullopt;
}
} // namespace Client::Gui
