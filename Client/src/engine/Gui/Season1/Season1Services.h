#pragma once

#include "Core/Expected.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Gui/GuiRenderInterface.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ITextureStore.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextCache.h"
#include "Render/TextureSlot.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>

// What a host's season1 elements share: mu-text's caches on the fonts of the screen's layout (as
// Render::Frame::SceneText follows it), one with premultiplied boxes in the GUI text slots and one with straight boxes
// in the straight ones, the fonts at the sizes skins ask for, and a log where each warning goes once.
namespace Client::Gui
{
class Season1Services
{
public:
    // The store, the render interface and the log outlive it. Without fonts there is no cache, and without letters no
    // sized fonts.
    Season1Services(Render::ITextureStore& store, GuiRenderInterface& render, Render::Frame::RasterizerFactory fonts,
                    Render::Text::SizedRasterizerFactory letters, Core::Log& log);
    ~Season1Services() = default;
    Season1Services(const Season1Services&) = delete;
    Season1Services& operator=(const Season1Services&) = delete;
    Season1Services(Season1Services&&) = delete;
    Season1Services& operator=(Season1Services&&) = delete;

    // Between frames: if the screen's layout changed (its size or the interface size), the layout's fonts and empty
    // caches. If they do not open, the old ones stay and the log says why. The sized fonts go: the sizes are another
    // layout's.
    void Follow(Core::PixelSize screen);
    // New, empty caches that give their slots from the first, the old ones' slots released: between frames, when no
    // window is left that drew a box. The fonts stay, and the next error of a text is logged again.
    void ForgetTheTexts();
    // The cache whose boxes `blend` draws: premultiplied for Premultiplied, straight for the ported 2D's blends. None
    // until fonts open.
    [[nodiscard]] Render::Text::TextCache* Text(Render::GuiBlend blend);
    // The labels' own cache, straight, for a mu-text or mu-labels with cache="labels". None until fonts open.
    [[nodiscard]] Render::Text::TextCache* LabelText();
    // The fonts at `pixelsPerEm`, opened the first time a text asks for them on this screen. None without letters or if
    // they do not open, which the log says once.
    [[nodiscard]] const Render::Text::IGlyphRasterizer* Letters(int pixelsPerEm);
    [[nodiscard]] Core::Log& Log() const;
    // The host's render interface, which a texture generated for a sized text is sampled through.
    [[nodiscard]] GuiRenderInterface& Render() const;
    void WarnOnce(const std::string& warning);
    // The errors of the elements' text drawers, so that each is logged once, not once for each element.
    [[nodiscard]] std::set<std::string>& LoggedTexts();

private:
    void MakeTheCaches(const Render::Text::IGlyphRasterizer& rasterizer);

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
    // The game's store as it is, for the straight boxes.
    Render::ITextureStore& m_straightStore;
    GuiRenderInterface& m_render;
    Render::Frame::RasterizerFactory m_fonts;
    Render::Text::SizedRasterizerFactory m_letters;
    // By pixels per em; none for an em whose fonts did not open.
    std::map<int, std::unique_ptr<Render::Text::IGlyphRasterizer>> m_sized;
    Core::Log& m_log;
    std::optional<Render::ScreenLayout> m_layout;
    std::unique_ptr<Render::Text::IGlyphRasterizer> m_rasterizer;
    // Made once, when the first fonts open; their changes keep them.
    std::unique_ptr<Render::Text::TextCache> m_cache;
    std::unique_ptr<Render::Text::TextCache> m_straightCache;
    std::unique_ptr<Render::Text::TextCache> m_labelCache;
    std::set<std::string> m_warned;
    std::set<std::string> m_loggedTexts;
};
} // namespace Client::Gui
