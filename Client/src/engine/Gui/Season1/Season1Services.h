#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneText.h"
#include "Render/ITextureStore.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"

#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>

// What a host's season1 elements share: mu-text's cache, in the GUI text slots on the fonts of the screen's layout
// (as Render::Frame::SceneText follows it), and a log where each warning goes once.
namespace Client::Gui
{
class Season1Services
{
public:
    // The store and the log outlive it. Without fonts there is no cache.
    Season1Services(Render::ITextureStore& store, Render::Frame::RasterizerFactory fonts, Core::Log& log);
    ~Season1Services() = default;
    Season1Services(const Season1Services&) = delete;
    Season1Services& operator=(const Season1Services&) = delete;
    Season1Services(Season1Services&&) = delete;
    Season1Services& operator=(Season1Services&&) = delete;

    // Between frames: if the screen changed, its layout's fonts and an empty cache. If they do not open, the old ones
    // stay and the log says why.
    void Follow(Core::PixelSize screen);
    // None until fonts open.
    [[nodiscard]] Render::Text::TextCache* Text();
    [[nodiscard]] Core::Log& Log() const;
    void WarnOnce(const std::string& warning);

private:
    // The game's store with each box's colors multiplied by its alpha, as the GUI blends.
    class PremultipliedStore final : public Render::ITextureStore
    {
    public:
        explicit PremultipliedStore(Render::ITextureStore& store);

        [[nodiscard]] Core::Expected<void, std::string>
        Load(std::span<const Data::Textures::LoadedTexture> textures) override;
        void Release(Render::TextureSlot slot) override;

    private:
        Render::ITextureStore& m_store;
    };

    PremultipliedStore m_store;
    Render::Frame::RasterizerFactory m_fonts;
    Core::Log& m_log;
    std::optional<Core::PixelSize> m_screen;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_rasterizer;
    // Made once, when the first fonts open; their changes keep it.
    std::unique_ptr<Render::Text::TextCache> m_cache;
    std::set<std::string> m_warned;
};
} // namespace Client::Gui
