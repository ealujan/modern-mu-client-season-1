#pragma once

#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/SkinFiles.h"
#include "Kernel/WindowLayouts.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "Ui/HelpView.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "gui/support/SkinWindows.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/ScopedInterfaceScale.h"
#include "support/ShopScenes.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// What the tests of the example skin's shop, vault, keypad, trade and personal shops share: each opened from the skin's
// folder and drawn with the views of its recorded states, and the checks on its texts, its cells and its buttons.
// `Document` is one of support/NpcWindowDocuments.h or support/ChaosFamilyDocuments.h.
namespace Client::GameGui
{
inline constexpr Core::PixelSize Xga{1024, 768};
// The four sizes the windows are looked at.
inline constexpr std::array<Core::PixelSize, 4> LookedAtScreens{{Xga, {1280, 720}, FullHd, {2560, 1440}}};
inline constexpr std::array<int, 3> InterfacePercents{75, 150, 200};
// A window beside the inventory, from its corner.
inline constexpr Box BesideWindow{0.0f, 0.0f, 190.0f, 433.0f};
inline constexpr std::string_view LongestZen = "2,000,000,000";

// `text` 40 % longer: more words after several, and more letters after one.
inline std::string Longer(const std::string& text)
{
    constexpr std::size_t LongerBy = 40;
    constexpr std::size_t WordLength = 6;
    constexpr std::size_t Whole = 100;
    if (text.empty())
        return text;
    const bool hasWords = text.find(' ') != std::string::npos;
    std::string longer = text;
    const std::size_t more = (text.size() * LongerBy + Whole - 1) / Whole;
    for (std::size_t letter = 0; letter < more; ++letter)
        longer.push_back(hasWords && letter % WordLength == 0 ? ' ' : 'e');
    return longer;
}

inline Ui::HelpView Longer(Ui::HelpView help)
{
    help.text = Longer(help.text);
    return help;
}

// The repository's skins with a rule more in the sheet the windows share and in the notices' and, if `longer`, with the
// words written in their documents 40 % longer.
class ExampleShopFiles final : public Gui::ISkinFiles
{
public:
    explicit ExampleShopFiles(bool longer, std::string rule = {}) : m_longer(longer), m_rule(std::move(rule)) {}

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        std::optional<std::string> text = m_files.Read(path);
        if (text.has_value() && (path.ends_with("objetos.rcss") || path.ends_with("evento-avisos.rcss")))
            *text += m_rule;
        if (text.has_value() && m_longer && path.ends_with(".rml"))
            return WithLongerWords(*text);
        return text;
    }
    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return m_files.Stamp(path);
    }
    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

private:
    // Whether `text`, what is between two tags, is the skin's own words.
    [[nodiscard]] static bool IsWords(std::string_view text)
    {
        return text.find("{{") == std::string_view::npos &&
               std::ranges::any_of(text,
                                   [](char letter) { return std::isalpha(static_cast<unsigned char>(letter)) != 0; });
    }

    // How long the tag or the comment that `document` starts with is. A tag's attributes may have a `>`.
    [[nodiscard]] static std::size_t LengthOfTheTag(std::string_view document)
    {
        if (document.starts_with("<!--"))
            return document.find('>', document.find("-->")) + 1;
        bool isQuoted = false;
        for (std::size_t at = 0; at < document.size(); ++at)
        {
            isQuoted = isQuoted != (document[at] == '"');
            if (document[at] == '>' && !isQuoted)
                return at + 1;
        }
        return document.size();
    }

    [[nodiscard]] static std::string WithLongerWords(std::string_view document)
    {
        std::string longer;
        while (!document.empty())
        {
            const bool isATag = document.starts_with('<');
            const std::string_view piece = document.substr(0, isATag ? LengthOfTheTag(document) : document.find('<'));
            longer += !isATag && IsWords(piece) ? Longer(std::string(piece)) : std::string(piece);
            document.remove_prefix(piece.size());
        }
        return longer;
    }

    bool m_longer;
    std::string m_rule;
    Gui::FolderSkinFiles m_files{InterfaceRoot()};
};

// A document of the example skin on a host of its own.
template <typename Document> class ExampleShop
{
public:
    explicit ExampleShop(Core::PixelSize screen, Render::Canvas canvas = Render::Canvas::Right,
                         const Gui::ISkinFiles* files = nullptr)
        : m_documents(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          m_canvas(Render::ScreenLayout::For(screen).Transform(canvas)),
          m_windows(m_documents.OpenWindows<typename Document::Windows>())
    {
    }

    [[nodiscard]] bool Opened() const
    {
        return m_windows != nullptr;
    }

    [[nodiscard]] Tests::SkinDocuments& Documents()
    {
        return m_documents;
    }

    // What the document draws of `view`, from its window's corner if it has one: a guild's mark is art. Its places are
    // Layout()'s.
    [[nodiscard]] DrawnWindow Draw(const typename Document::View& view)
    {
        m_layout = m_windows->Show(view, m_canvas);
        glm::vec2 corner{0.0f};
        if constexpr (requires { m_layout.window; })
            corner = {static_cast<float>(m_layout.window.left), static_cast<float>(m_layout.window.top)};
        m_documents.list.ClearCommands();
        m_windows->Draw(m_canvas, m_documents.list);
        return ReadTheList(m_documents, m_canvas, corner, m_art, Render::FirstGuildMarkTextureSlot.value,
                           Render::FirstGuiImageTextureSlot.value);
    }

    [[nodiscard]] const typename Document::Layout& Layout() const
    {
        return m_layout;
    }

    void ExpectTheExamplesOwnFiles(std::string_view name, std::string_view gameArt = {}) const
    {
        GameGui::ExpectTheExamplesOwnFiles(*m_documents.host, std::span(&name, 1), gameArt);
        Tests::ExpectNoWarning(m_documents.sink);
    }

private:
    std::vector<Data::Textures::Texture> m_art = ExampleArt();
    Tests::SkinDocuments m_documents;
    Render::CanvasTransform m_canvas;
    std::unique_ptr<typename Document::Windows> m_windows;
    typename Document::Layout m_layout{};
};

// The 8 x `rows` cells of 20 of `grid` are drawn over it, and stand at the height of the inventory's rows.
inline void ExpectTheCells(const DrawnWindow& drawn, const Kernel::LayoutBox& grid, std::size_t rows)
{
    constexpr std::int32_t InventoryGridTop = 193;
    constexpr std::int32_t CellSize = 20;
    constexpr std::size_t Columns = 8;
    EXPECT_EQ(grid.width, static_cast<std::int32_t>(Columns) * CellSize);
    EXPECT_EQ(grid.height, static_cast<std::int32_t>(rows) * CellSize);
    EXPECT_EQ((InventoryGridTop - grid.top) % CellSize, 0) << grid.top;
    for (std::size_t cell = 0; cell < Columns * rows; ++cell)
    {
        const Box box = BoxOf({grid.left + static_cast<std::int32_t>(cell % Columns) * CellSize,
                               grid.top + static_cast<std::int32_t>(cell / Columns) * CellSize, CellSize, CellSize});
        EXPECT_TRUE(std::ranges::any_of(drawn.flats, [&box](const DrawnPiece& flat)
                                        { return AreNear(flat.box, box, 2.0f * HalfAPixel); }))
            << "cell " << cell;
    }
}

// No text of `drawn` crosses an edge of `places`: it is inside one of them or apart.
inline void ExpectNoTextCrosses(const DrawnWindow& drawn, std::span<const Box> places)
{
    for (const DrawnPiece& text : drawn.texts)
    {
        for (const Box& place : places)
            EXPECT_TRUE(IsInside(text.box, place, 0.0f) || !Overlap(text.box, place))
                << ::testing::PrintToString(text.box) << " and " << ::testing::PrintToString(place);
    }
}

// The button at `zone` is drawn over it, edge to edge, and its words are inside it.
inline void ExpectTheButton(const DrawnWindow& drawn, const Kernel::LayoutBox& zone)
{
    const Box box = BoxOf(zone);
    SCOPED_TRACE(::testing::PrintToString(box));
    EXPECT_TRUE(std::ranges::any_of(drawn.art, [&box](const DrawnPiece& art)
                                    { return AreNear(art.box, box, 2.0f * HalfAPixel); }));
    const std::vector<DrawnPiece> words = TextsIn(drawn, box);
    EXPECT_FALSE(words.empty());
    for (const DrawnPiece& word : words)
        EXPECT_TRUE(IsInside(word.box, box, 0.0f)) << ::testing::PrintToString(word.box);
}

// What is drawn on `zone`: the texture and the tint of its art, and the color of its words.
struct ButtonLook
{
    std::vector<std::uint16_t> art;
    std::vector<glm::vec4> tints;
    std::vector<glm::vec4> words;

    friend bool operator==(const ButtonLook&, const ButtonLook&) = default;
};

inline ButtonLook LookOf(const DrawnWindow& drawn, const Kernel::LayoutBox& zone)
{
    // The light of a button that is on goes 5 around it.
    constexpr float Light = 5.5f;
    const Box box = BoxOf(zone);
    const Box around{box.left - Light, box.top - Light, box.right + Light, box.bottom + Light};
    ButtonLook look;
    for (const DrawnPiece& art : drawn.art)
    {
        if (!IsInside(art.box, around, 0.0f) || !art.texture.has_value())
            continue;
        look.art.push_back(art.texture->value);
        look.tints.push_back(art.color);
    }
    for (const DrawnPiece& text : TextsIn(drawn, box))
        look.words.push_back(text.color);
    return look;
}

// Of `buttons`, only the one at `changed` has another look in `now`.
inline void ExpectOnlyItChanges(const DrawnWindow& before, const DrawnWindow& now,
                                std::span<const Kernel::LayoutBox> buttons, std::size_t changed)
{
    for (std::size_t button = 0; button < buttons.size(); ++button)
        EXPECT_EQ(LookOf(now, buttons[button]) != LookOf(before, buttons[button]), button == changed) << button;
}

// The texts of `now` are `before`'s, each in its place: no help came with the mouse over a button that says its name.
inline void ExpectTheSameTexts(const DrawnWindow& before, const DrawnWindow& now)
{
    ASSERT_EQ(now.texts.size(), before.texts.size());
    for (std::size_t text = 0; text < now.texts.size(); ++text)
        EXPECT_TRUE(AreNear(now.texts[text].box, before.texts[text].box, HalfAPixel))
            << ::testing::PrintToString(now.texts[text].box);
}

// The game's data and the views of the window's recorded states.
template <typename Document> class ExampleShopTest : public Tests::GoldenDataTest
{
protected:
    using View = typename Document::View;

    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
    }

    // Each recorded state that shows the window, by its name.
    [[nodiscard]] std::vector<std::pair<std::string, View>> RecordedViews() const
    {
        std::vector<std::pair<std::string, View>> views;
        for (const Tests::PieceState& state : Document::States())
        {
            Tests::ShopScene scene(m_data, FullHd);
            if (auto view = Document::ViewOf(scene, state))
                views.emplace_back(state.name, *std::move(view));
        }
        return views;
    }

    [[nodiscard]] View ViewNamed(std::string_view name) const
    {
        for (auto& [state, view] : RecordedViews())
        {
            if (state == name)
                return view;
        }
        ADD_FAILURE() << "no state " << name;
        return {};
    }

    // Every text of `views` is inside `window` and whole. `check` looks at each drawing with its places. If `longer`,
    // the skin's own words are 40 % longer; the views' are the caller's.
    using Check = std::function<void(const DrawnWindow& drawn, const typename Document::Layout& layout)>;
    void ExpectWholeTextsOf(std::span<const View> views, bool longer, const Box& window, const Check& check,
                            Render::Canvas canvas = Render::Canvas::Right) const
    {
        const ExampleShopFiles limited(longer);
        const ExampleShopFiles unlimited(longer, ".letra { overflow: visible; text-overflow: clip; }");
        const ExampleShopFiles cut(longer, std::string(CutAtFixedBoxes));
        const auto expectOn = [&](Core::PixelSize screen)
        {
            SCOPED_TRACE(std::format("{}x{}", screen.width, screen.height));
            std::vector<DrawnWindow> drawn;
            // One host at a time: the process has one RmlUi.
            {
                ExampleShop<Document> shop(screen, canvas, &limited);
                ASSERT_TRUE(shop.Opened());
                for (const View& view : views)
                {
                    drawn.push_back(shop.Draw(view));
                    check(drawn.back(), shop.Layout());
                }
            }
            {
                ExampleShop<Document> shop(screen, canvas, &unlimited);
                ASSERT_TRUE(shop.Opened());
                for (std::size_t view = 0; view < views.size(); ++view)
                {
                    SCOPED_TRACE(view);
                    ExpectWholeTexts(drawn[view], shop.Draw(views[view]), window);
                }
            }
            ExampleShop<Document> shop(screen, canvas, &cut);
            ASSERT_TRUE(shop.Opened());
            for (const View& view : views)
                ExpectNoLineCut(shop.Draw(view));
        };
        for (const Core::PixelSize screen : LookedAtScreens)
            expectOn(screen);
        for (const int percent : InterfacePercents)
        {
            SCOPED_TRACE(percent);
            const Tests::ScopedInterfaceScale scale(percent);
            expectOn(FullHd);
        }
    }

    Tables::GameData m_data;
};
} // namespace Client::GameGui
