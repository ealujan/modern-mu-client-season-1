#pragma once

#include "Core/Expected.h"
#include "Core/ILogSink.h"
#include "Core/Log.h"
#include "Core/PixelSize.h"
#include "Gui/BarWindows.h"
#include "Gui/GuiModel.h"
#include "Gui/KeepScreen.h"
#include "Gui/OptionsPanel.h"
#include "Gui/OptionsSettings.h"
#include "Gui/OptionsTarget.h"
#include "Platform/Resolution.h"
#include "Render/Frame/SceneText.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/IGlyphRasterizer.h"
#include "Render/Text/SizedRasterizerFactory.h"
#include "Render/Text/TextBox.h"
#include "Ui/BarDragons.h"
#include "support/GoldenDir.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <regex>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the tests of season1's options and of every skin share: the windows' models as their documents bind them, the
// letters that write down what they are asked to draw, and a target that counts what reaches the game.
namespace Client::GameGui
{
inline constexpr Core::PixelSize FullHd{1920, 1080};
inline constexpr std::array<Platform::Resolution, 3> Sizes{{{1280, 720}, {1600, 900}, {1920, 1080}}};
inline constexpr int FullHdSize = 2;
inline constexpr std::string_view OptionsWindow = "opciones";
inline constexpr std::string_view KeepWindow = "mantener";
inline constexpr int NormalLetter = 6;

inline OptionsView FullHdView()
{
    OptionsView view;
    view.resolution = FullHdSize;
    return view;
}

// 1920 x 1080 accepted as 1600 x 900, in the same mode.
inline ScreenChange ToSixteenByNine()
{
    return {.before = {1920, 1080}, .after = {1600, 900}, .beforeMode = 0, .afterMode = 0, .saved = {}};
}

inline std::filesystem::path InterfaceRoot()
{
    return Tests::RepoDataDir().parent_path() / "Interface";
}

// Normal letters 6 columns wide and the cell as tall as the layout's font. Writes down each text it rasterizes, which
// the host's cache asks for once, the first time a document draws it: the texts drawn, in the document's order.
class RecordingFont final : public Render::Text::IGlyphRasterizer
{
public:
    RecordingFont(const Render::ScreenLayout& layout, std::vector<std::string>& texts)
        : m_layout(layout), m_texts(texts)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind font, std::string_view text) const override
    {
        return {static_cast<int>(text.size()) * NormalLetter, Render::Text::FontHeightFor(font, m_layout)};
    }

    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask /*ink*/) const override
    {
        m_texts.emplace_back(text);
    }

private:
    Render::ScreenLayout m_layout;
    std::vector<std::string>& m_texts;
};

inline Render::Frame::RasterizerFactory RecordingFonts(std::vector<std::string>& texts)
{
    return [&texts](const Render::ScreenLayout& layout)
               -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    { return std::unique_ptr<Render::Text::IGlyphRasterizer>(std::make_unique<RecordingFont>(layout, texts)); };
}

// The fonts a skin's mu-letter-size asks for, one column a letter so that each text is one tile of its mask: like
// RecordingFont, it writes down each text the first time a mu-text draws it, and in `ems` the em it was drawn at.
class RecordingLetters final : public Render::Text::IGlyphRasterizer
{
public:
    static constexpr std::uint8_t Inked = 0xff;

    RecordingLetters(int pixelsPerEm, std::vector<std::string>& texts, std::map<std::string, int>& ems)
        : m_pixelsPerEm(pixelsPerEm), m_texts(texts), m_ems(ems)
    {
    }

    [[nodiscard]] Render::Text::TextExtent Measure(Render::Text::FontKind /*font*/,
                                                   std::string_view text) const override
    {
        return {static_cast<int>(text.size()), m_pixelsPerEm};
    }

    // Every pixel inked, so that a text's texture is all its color.
    void DrawInk(Render::Text::FontKind /*font*/, std::string_view text, int /*firstColumn*/,
                 Render::Text::InkMask ink) const override
    {
        m_texts.emplace_back(text);
        m_ems[std::string(text)] = m_pixelsPerEm;
        std::ranges::fill(ink, Inked);
    }

private:
    int m_pixelsPerEm;
    std::vector<std::string>& m_texts;
    std::map<std::string, int>& m_ems;
};

inline Render::Text::SizedRasterizerFactory RecordingSizedFonts(std::vector<std::string>& texts,
                                                                std::map<std::string, int>& ems)
{
    return
        [&texts, &ems](int pixelsPerEm) -> Core::Expected<std::unique_ptr<Render::Text::IGlyphRasterizer>, std::string>
    {
        return std::unique_ptr<Render::Text::IGlyphRasterizer>(
            std::make_unique<RecordingLetters>(pixelsPerEm, texts, ems));
    };
}

// Counts what reaches the game.
class CountingTarget final : public OptionsTarget
{
public:
    void ApplyOption(const OptionsEvent& /*event*/) override
    {
        ++calls;
    }
    void SetBarDragons(Ui::BarDragons /*dragons*/) override
    {
        ++calls;
    }
    void SetVSync(bool /*on*/) override
    {
        ++calls;
    }
    void SetFpsLimit(int /*fps*/) override
    {
        ++calls;
    }
    void SetSceneScale(int /*renderScale*/, int /*sharpness*/) override
    {
        ++calls;
    }
    bool SetSounds(bool /*on*/) override
    {
        ++calls;
        return audioLive;
    }
    bool SetMusic(bool /*on*/) override
    {
        ++calls;
        return audioLive;
    }
    bool TakesSoundsNow(bool /*on*/) const override
    {
        return audioLive;
    }
    bool TakesMusicNow(bool /*on*/) const override
    {
        return audioLive;
    }
    ScreenAnswer SetScreen(Platform::Resolution /*size*/, int /*displayMode*/) override
    {
        ++calls;
        return ScreenAnswer::Changed;
    }
    void SetInterfaceSize(int /*percent*/) override
    {
        ++calls;
    }

    int calls = 0;
    // What the sounds and the music answer: false when the audio started without them.
    bool audioLive = true;
};

inline bool IsProblem(Core::LogLevel level)
{
    return level == Core::LogLevel::Warning || level == Core::LogLevel::Error;
}

inline std::string FileText(const std::filesystem::path& file)
{
    std::ifstream stream(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

// The actions a document calls in its data-event attributes, and the statements that are not a call.
struct DocumentEvents
{
    std::vector<std::string> actions;
    std::vector<std::string> notCalls;
};

inline DocumentEvents EventsOf(const std::string& rml)
{
    static const std::regex Event(R"(data-event-[a-z]+="([^"]*)\")");
    static const std::regex Call(R"(^\s*([A-Za-z_]\w*)\s*\()");
    DocumentEvents events;
    for (auto match = std::sregex_iterator(rml.begin(), rml.end(), Event); match != std::sregex_iterator(); ++match)
    {
        std::istringstream statements((*match)[1].str());
        for (std::string statement; std::getline(statements, statement, ';');)
        {
            std::smatch call;
            if (std::regex_search(statement, call, Call))
                events.actions.push_back(call[1].str());
            else
                events.notCalls.push_back(statement);
        }
    }
    return events;
}

// A window's model as its documents bind it. A window with a document adds its row to ModelFor.
struct WindowModel
{
    explicit WindowModel(std::string name) : model(std::move(name)) {}

    // The model the window's documents bind: the bar's own, or `model`.
    Gui::GuiModel& Bound()
    {
        return bar.has_value() ? bar->Model() : model;
    }

    Gui::GuiModel model;
    std::optional<OptionsPanel> options;
    std::optional<KeepScreen> keep;
    std::optional<BarModel> bar;
};

inline std::unique_ptr<WindowModel> ModelFor(std::string_view window, OptionsTarget& target, Core::Log& log)
{
    if (window == OptionsWindow)
    {
        auto opened = std::make_unique<WindowModel>(std::string(OptionsModelName));
        opened->options.emplace(opened->model, FullHdView(), FullHdView(), Sizes, FullHd, target, log);
        return opened;
    }
    if (window == KeepWindow)
    {
        auto opened = std::make_unique<WindowModel>(std::string(KeepScreenModelName));
        opened->keep.emplace(opened->model, ToSixteenByNine(), target, log);
        return opened;
    }
    if (std::ranges::find(BarDocuments, window) != BarDocuments.end())
    {
        auto opened = std::make_unique<WindowModel>(std::string(BarModelName));
        opened->bar.emplace();
        return opened;
    }
    return nullptr;
}
} // namespace Client::GameGui
