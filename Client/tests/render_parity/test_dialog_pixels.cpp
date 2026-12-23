#include "Core/Expected.h"
#include "Core/PixelSize.h"
#include "Data/Textures/TextureSet.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/GuiDrawList.h"
#include "Render/QuadCorner.h"
#include "Render/SpriteBatch.h"
#include "Render/SpriteVertex.h"
#include "Render/TextureSlot.h"
#include "Tables/GameData.h"
#include "support/BarArt.h"
#include "support/DialogDocuments.h"
#include "support/DialogScenes.h"
#include "support/GoldenDir.h"
#include "support/GuiParity.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"
#include "support/PictureDifference.h"
#include "support/SkinDocuments.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The Esc menu, the notices, the boxes, the questions and the mix drawn by season1's documents are the ported dialogs,
// pixel for pixel (the spec's "0 pixels of difference"): each recorded state's quads (data/dialogs/quads.txt, as the
// batch held them) go through SpriteBatch on one frame, the documents (shown by the HUD's function, as the game does)
// through the GUI on another, over a black world, on OpenGL and on SDL GPU, at both sizes.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize Xga{1024, 768};
constexpr Core::PixelSize FullHd{1920, 1080};
// 0x61ccb0's art of the dialogs: Message_box, ok, ok2, cancel and cancel2; the boxes' frame (Message_box1 and 2), the
// paged arrows (CursorSitDown), 0xa8's button (win_button) and the bundle list's bar (win_scrollbar).
constexpr std::array<std::uint16_t, 13> DialogArtSlots{0xf0, 0xf1,  0xf2,  0xf3,  0xf4,  0xfb, 0xfc,
                                                       0x09, 0x646, 0x649, 0x10f, 0x667, 0x668};

Render::Color ColorOf(const std::array<std::uint32_t, 4>& bits)
{
    return Render::Color{.red = std::bit_cast<float>(bits[0]),
                         .green = std::bit_cast<float>(bits[1]),
                         .blue = std::bit_cast<float>(bits[2]),
                         .alpha = std::bit_cast<float>(bits[3])};
}

Render::QuadCorner CornerOf(const DrawnVertex& vertex)
{
    return Render::QuadCorner{.x = std::bit_cast<float>(vertex.bits[0]),
                              .y = std::bit_cast<float>(vertex.bits[1]),
                              .u = std::bit_cast<float>(vertex.bits[2]),
                              .v = std::bit_cast<float>(vertex.bits[3])};
}

void SetBlend(Render::SpriteBatch& sprites, Render::GuiBlend blend)
{
    switch (blend)
    {
    case Render::GuiBlend::AlphaNoTest:
        sprites.SetBlendWithoutAlphaTest();
        return;
    case Render::GuiBlend::Opaque:
        sprites.SetBlend(Render::BlendMode::Opaque);
        return;
    case Render::GuiBlend::Additive:
        sprites.SetBlend(Render::BlendMode::Additive);
        return;
    case Render::GuiBlend::Alpha:
        sprites.SetBlend(Render::BlendMode::Alpha);
        return;
    case Render::GuiBlend::Premultiplied:
        ADD_FAILURE() << "the ported 2D has no premultiplied blend";
        return;
    }
}

class DialogPixelsTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        m_art.emplace(m_dataRoot, DialogArtSlots);
        ASSERT_FALSE(HasFailure());
        const std::filesystem::path quads = std::filesystem::path(MU_CLIENT_TEST_DATA_DIR) / "dialogs" / "quads.txt";
        for (RecordedCase& recorded : ReadRecordedCases(quads))
        {
            std::string key = std::format("{}x{} {}", recorded.screen.width, recorded.screen.height, recorded.name);
            m_ported.emplace(std::move(key), std::move(recorded));
        }
        ASSERT_FALSE(m_ported.empty());
    }

    // The recorded quads of the case `key`, on `sprites`; each text in the slot `texts` has for its name.
    void DrawPorted(Render::SpriteBatch& sprites, const RecordedCase& ported,
                    const std::map<std::string, Render::TextureSlot>& texts) const
    {
        const std::vector<DrawnVertex>& vertices = ported.vertices;
        for (std::size_t first = 0; first + 6 <= vertices.size(); first += 6)
        {
            const DrawnVertex& quad = vertices[first];
            SetBlend(sprites, quad.blend);
            const Render::Color color = ColorOf(quad.color);
            sprites.Append({CornerOf(vertices[first]), CornerOf(vertices[first + 1]), CornerOf(vertices[first + 2]),
                            CornerOf(vertices[first + 5])},
                           {color, color, color, color}, SlotOf(quad.texture, texts));
        }
    }

    std::optional<Render::TextureSlot> SlotOf(const std::string& name,
                                              const std::map<std::string, Render::TextureSlot>& texts) const
    {
        if (name.empty())
            return std::nullopt;
        const auto text = texts.find(name);
        if (text != texts.end())
            return text->second;
        const std::optional<std::uint16_t> art = m_art->SlotOfFile(name);
        EXPECT_TRUE(art.has_value()) << name;
        return Render::TextureSlot{art.value_or(0)};
    }

    // Both backends draw the ported quads and the documents, and each draws the two alike: not a pixel apart.
    void ExpectTheSamePixelsOn(Core::PixelSize screen, const std::vector<const DialogState*>& states,
                               std::size_t expected)
    {
        ASSERT_EQ(states.size(), expected);
        ParityTargets targets(screen);
        targets.Open(TinyFonts(m_folder.Path()));
        if (IsSkipped() || HasFatalFailure())
            return;
        ASSERT_TRUE(targets.Load(m_art->Loaded()).HasValue());
        DialogDocuments windows(screen);
        ASSERT_TRUE(windows.Opened());
        for (const DialogState* state : states)
        {
            SCOPED_TRACE(std::format("{} at {}", state->name, screen.width));
            ExpectTheSameFrames(targets, windows, *state);
        }
        targets.Close();
    }

    void ExpectTheSameFrames(ParityTargets& targets, DialogDocuments& windows, const DialogState& state)
    {
        const Core::PixelSize screen = windows.screen;
        const auto ported = m_ported.find(std::format("{}x{} {}", screen.width, screen.height, state.name));
        ASSERT_NE(ported, m_ported.end());
        DialogScene scene(m_data);
        scene.sprites.Begin(screen);
        scene.Open(state);
        SkinDocuments& documents = windows.documents;
        documents.list.ClearCommands();
        ASSERT_TRUE(windows.DrawThePiece(scene, state.piece).HasValue());
        const std::vector<GuiPiece> pieces = PiecesOf(documents.list);
        std::map<std::string, Render::TextureSlot> texts;
        std::vector<Data::Textures::LoadedTexture> textures;
        KeepTheTexts(documents, texts, textures);
        for (Data::Textures::LoadedTexture& texture : UploadedTo(documents.store))
            textures.push_back(std::move(texture));
        ASSERT_TRUE(targets.Load(textures).HasValue());

        const ParityPictures drawnPorted = targets.Draw([&](Render::Frame::SceneCanvas& canvas)
                                                        { DrawPorted(canvas.sprites, ported->second, texts); });
        const ParityPictures drawn =
            targets.Draw([&pieces](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        if (!ported->second.vertices.empty())
        {
            // The dialog is on both pictures: a black one would be "identical" too.
            EXPECT_NE(std::ranges::count(drawnPorted.openGl, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.openGl.size()));
            EXPECT_NE(std::ranges::count(drawnPorted.sdlGpu, std::uint8_t{0}),
                      static_cast<std::ptrdiff_t>(drawnPorted.sdlGpu.size()));
        }
        EXPECT_EQ(ComparePictures(drawn.openGl, drawnPorted.openGl), PictureDifference{}) << "OpenGL";
        EXPECT_EQ(ComparePictures(drawn.sdlGpu, drawnPorted.sdlGpu), PictureDifference{}) << "SDL GPU";
    }

    // The texts the layer drew, each as a texture of the ported side under its name, in the game's text slots.
    void KeepTheTexts(const SkinDocuments& documents, std::map<std::string, Render::TextureSlot>& texts,
                      std::vector<Data::Textures::LoadedTexture>& textures) const
    {
        for (const Render::GuiDrawCommand& command : documents.list.Commands())
        {
            if (!command.texture.has_value() || !IsGuiText(*command.texture))
                continue;
            const std::string name = TextNamed(documents.store, *command.texture);
            if (texts.contains(name))
                continue;
            Data::Textures::LoadedTexture text = *documents.store.Find(*command.texture);
            const Render::TextureSlot slot{
                static_cast<std::uint16_t>(Render::FirstTextTextureSlot.value + texts.size())};
            text.slot = slot.value;
            texts.emplace(name, slot);
            textures.push_back(std::move(text));
        }
    }

    TemporaryFolder m_folder{"dialog-pixels"};
    Tables::GameData m_data;
    std::optional<BarArt> m_art;
    std::map<std::string, RecordedCase, std::less<>> m_ported;
};

// Each half is its own case, for its time.
std::vector<const DialogState*> HalfOf(std::vector<const DialogState*> states, std::size_t half)
{
    const std::size_t middle = states.size() / 2;
    if (half == 0)
        states.resize(middle);
    else
        states.erase(states.begin(), states.begin() + static_cast<std::ptrdiff_t>(middle));
    return states;
}

// Every state of each group: a fill that starts to stop must not drop one without a word.
constexpr std::size_t NoticeStates = 67;
constexpr std::size_t HalfOfTheBoxStates = 69;
constexpr std::size_t MixStates = 37;
// Every recorded state of the panels' dialog and of the /move window, by screen.
constexpr std::size_t PanelAndMoveStatesAtBothSizes = 28;

TEST_F(DialogPixelsTest, ThePanelsDialogAndMoveArePixelIdenticalAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, PanelAndMoveStates(Xga), PanelAndMoveStatesAtBothSizes);
}

TEST_F(DialogPixelsTest, ThePanelsDialogAndMoveArePixelIdenticalAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, PanelAndMoveStates(FullHd), PanelAndMoveStatesAtBothSizes);
}

TEST_F(DialogPixelsTest, TheMoveWindowsOfTheOtherDesignWidthsArePixelIdentical)
{
    for (const auto& [screen, count] :
         {std::pair{Core::PixelSize{640, 480}, std::size_t{4}}, std::pair{Core::PixelSize{800, 600}, std::size_t{1}},
          std::pair{Core::PixelSize{1280, 1024}, std::size_t{1}}})
        ExpectTheSamePixelsOn(screen, PanelAndMoveStates(screen), count);
}

TEST_F(DialogPixelsTest, TheMixIsPixelIdenticalAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, MixDocumentStates(m_data), MixStates);
}

TEST_F(DialogPixelsTest, TheMixIsPixelIdenticalAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, MixDocumentStates(m_data), MixStates);
}

TEST_F(DialogPixelsTest, TheNoticesArePixelIdenticalAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, MenuAndNoticeStates(m_data), NoticeStates);
}

TEST_F(DialogPixelsTest, TheNoticesArePixelIdenticalAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, MenuAndNoticeStates(m_data), NoticeStates);
}

TEST_F(DialogPixelsTest, TheFirstHalfOfTheBoxesAndQuestionsIsPixelIdenticalAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, HalfOf(BoxAndQuestionDocumentStates(m_data), 0), HalfOfTheBoxStates);
}

TEST_F(DialogPixelsTest, TheSecondHalfOfTheBoxesAndQuestionsIsPixelIdenticalAt1024x768)
{
    ExpectTheSamePixelsOn(Xga, HalfOf(BoxAndQuestionDocumentStates(m_data), 1), HalfOfTheBoxStates);
}

TEST_F(DialogPixelsTest, TheFirstHalfOfTheBoxesAndQuestionsIsPixelIdenticalAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, HalfOf(BoxAndQuestionDocumentStates(m_data), 0), HalfOfTheBoxStates);
}

TEST_F(DialogPixelsTest, TheSecondHalfOfTheBoxesAndQuestionsIsPixelIdenticalAt1920x1080)
{
    ExpectTheSamePixelsOn(FullHd, HalfOf(BoxAndQuestionDocumentStates(m_data), 1), HalfOfTheBoxStates);
}
} // namespace
} // namespace Client::Tests
