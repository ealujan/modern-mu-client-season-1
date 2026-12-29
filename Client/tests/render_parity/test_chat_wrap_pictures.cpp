#include "Gui/ChatWindows.h"
#include "Chat/ChatLogDraw.h"
#include "Chat/ChatViews.h"
#include "Core/Environment.h"
#include "Core/PathText.h"
#include "Core/PixelSize.h"
#include "Render/CanvasScope.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneCanvas.h"
#include "Render/ScreenLayout.h"
#include "Render/Text/FontSet.h"
#include "Render/Text/TextStyle.h"
#include "Tables/GameData.h"
#include "Ui/ChatLog.h"
#include "support/SkinDocuments.h"
#include "support/GoldenDir.h"
#include "support/GuiPieces.h"
#include "support/ParityPictures.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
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

// The pictures of the chat log's word cut (chat Task 4), for the owner to judge before the chat log stops cutting
// words: the log drawn by season1's chat.rml offscreen at 1920 x 1080 over a black world, out of its window and in it,
// once with the lines the original made (WrapByWidth's two, a word cut in two, the rest lost) and once with the game's
// (Task 12, WrapAtWords: the last space that fits, as many lines as the text needs). The test writes
// only with MU_CHAT_WRAP_PICTURES=<folder> and is skipped otherwise; the folder is outside the repository.
namespace Client::Tests
{
namespace
{
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr const char* PicturesVariable = "MU_CHAT_WRAP_PICTURES";
constexpr const char* FontVariable = "MU_CLIENT_FONT_FILE";
constexpr const char* DefaultFont = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
constexpr int Zoom = 2;
constexpr int Margin = 6;
constexpr int Gutter = 16;
constexpr std::uint8_t GutterGray = 48;
constexpr std::int32_t PictureRows = 16;
constexpr std::int32_t WhisperType = 0;
constexpr std::int32_t ChatType = 3;
// 0x45bb20: with fewer bytes than this between the name and the text, the message goes in whole.
constexpr std::size_t ShortMessageBytes = 0x14;
// The log in its window (the step's corner with nothing open on the left) and out of it.
constexpr std::int32_t WindowX = 0xba;
constexpr std::int32_t WindowY = 0x1a4;
constexpr std::int32_t FreeX = -10;
constexpr std::int32_t FreeY = 0x65;

enum class Cut : std::uint8_t
{
    Original,
    AtWords,
};

struct Message
{
    std::string name;
    std::string text;
    std::int32_t type;
};

// The texts of chat Task 1's mensaje-largo stretch (tests/support/ChatScript.cpp, LongMessages): a word of 60 letters
// and the line of 50 bytes with accents, in Windows-1252 bytes as the packets bring them. Before them, a short line, a
// long whisper and a chat line of 141 bytes that WrapByWidth cuts inside "juntamos" (after "jun", 51 bytes) and
// WrapAtWords cuts at the space before it (index 47).
std::vector<Message> TheMessages()
{
    std::string accents = "\xBFVamos \xF1"
                          "and\xFA y man\xE1 a Devias hoy, \xF1"
                          "and\xFA?";
    accents.resize(50, '.');
    return {Message{.name = "Zorzal", .text = "hola a todos", .type = ChatType},
            Message{.name = "Hornero",
                    .text = "\xBFVamos a Devias ma\xF1"
                            "ana a la torre? Trae pociones y el mapa de Atlans, que es largo el camino.",
                    .type = WhisperType},
            Message{.name = "Gaviota",
                    .text = "\xBF"
                            "Alguien se anima a ir a Devias esta noche? Nos juntamos frente a la torre, traigan "
                            "pociones de man\xE1 y de vida, y avisen si quieren que vaya.",
                    .type = ChatType},
            Message{.name = "Zorzal", .text = std::string(60, 'w'), .type = ChatType},
            Message{.name = "\xD1"
                            "and\xFA",
                    .text = accents,
                    .type = ChatType}};
}

// What 0x45bb20 did with a long text before chat Task 12: two lines of WrapByWidth, the first with the name, the second
// pushed in front of it without one, and the rest lost.
void AddWithTheOriginalsCut(Ui::ChatLogState& log, const Ui::ChatMeasure& measure, const Message& message)
{
    Ui::ChatEntry entry{.name = message.name, .text = message.text, .type = message.type};
    if (message.name.size() + message.text.size() < ShortMessageBytes)
    {
        log.entries.push_front(entry);
        return;
    }
    auto wrapped =
        Ui::WrapByWidth(message.text, measure.measure, measure.dcFont, measure.screen, Ui::ChatWrapWidth, 2, 0);
    ASSERT_TRUE(wrapped.HasValue()) << wrapped.Error();
    for (const std::string& line : wrapped.Value().lines)
    {
        if (line.empty())
            continue;
        entry.text = line;
        log.entries.push_front(entry);
        entry.name.clear();
    }
}

void FillTheLog(Ui::ChatLogState& log, Ui::ChatModes modes, const Ui::ChatMeasure& measure, Cut cut, std::size_t first)
{
    const std::vector<Message> messages = TheMessages();
    for (const Message& message : std::span(messages).subspan(first))
    {
        if (cut == Cut::Original)
        {
            AddWithTheOriginalsCut(log, measure, message);
            continue;
        }
        const auto added = Ui::AddToTheLog(log, modes, measure, message.name, message.text, message.type, 0, false);
        ASSERT_TRUE(added.HasValue()) << added.Error();
    }
}

// A picture with its rows from the top, as the sheet is composed; the reader's come from the bottom one.
struct Image
{
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgb;

    Image(int pictureWidth, int pictureHeight, std::uint8_t fill = 0)
        : width(pictureWidth), height(pictureHeight),
          rgb(static_cast<std::size_t>(pictureWidth) * static_cast<std::size_t>(pictureHeight) * 3, fill)
    {
    }

    [[nodiscard]] std::uint8_t* Pixel(int x, int y)
    {
        return &rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 3];
    }
    [[nodiscard]] const std::uint8_t* Pixel(int x, int y) const
    {
        return &rgb[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 3];
    }
};

Image FromTheReader(const std::vector<std::uint8_t>& picture, Core::PixelSize size)
{
    Image image(size.width, size.height);
    for (int y = 0; y < size.height; ++y)
    {
        const std::size_t from =
            static_cast<std::size_t>(size.height - 1 - y) * static_cast<std::size_t>(size.width) * 3;
        std::copy_n(picture.begin() + static_cast<std::ptrdiff_t>(from), static_cast<std::size_t>(size.width) * 3,
                    image.Pixel(0, y));
    }
    return image;
}

std::vector<std::uint8_t> ToTheReader(const Image& image)
{
    std::vector<std::uint8_t> picture;
    picture.reserve(image.rgb.size());
    for (int y = image.height - 1; y >= 0; --y)
        picture.insert(picture.end(), image.Pixel(0, y), image.Pixel(0, y) + static_cast<std::size_t>(image.width) * 3);
    return picture;
}

struct Box
{
    int left = 0;
    int top = 0;
    int right = 0;
    int bottom = 0;
};

// The smallest box with every pixel that is not black, grown by the margin; none when the picture is all black.
std::optional<Box> LitBox(const Image& image)
{
    Box box{.left = image.width, .top = image.height, .right = -1, .bottom = -1};
    for (int y = 0; y < image.height; ++y)
    {
        for (int x = 0; x < image.width; ++x)
        {
            const std::uint8_t* pixel = image.Pixel(x, y);
            if (pixel[0] == 0 && pixel[1] == 0 && pixel[2] == 0)
                continue;
            box = Box{.left = std::min(box.left, x),
                      .top = std::min(box.top, y),
                      .right = std::max(box.right, x),
                      .bottom = std::max(box.bottom, y)};
        }
    }
    if (box.right < 0)
        return std::nullopt;
    return Box{.left = std::max(box.left - Margin, 0),
               .top = std::max(box.top - Margin, 0),
               .right = std::min(box.right + Margin, image.width - 1),
               .bottom = std::min(box.bottom + Margin, image.height - 1)};
}

Box Union(const Box& first, const Box& second)
{
    return Box{.left = std::min(first.left, second.left),
               .top = std::min(first.top, second.top),
               .right = std::max(first.right, second.right),
               .bottom = std::max(first.bottom, second.bottom)};
}

// `box` of `source`, each pixel Zoom times as wide and tall, on `target` from (x, y).
void PasteZoomed(Image& target, const Image& source, const Box& box, int x, int y)
{
    for (int row = box.top; row <= box.bottom; ++row)
    {
        for (int column = box.left; column <= box.right; ++column)
        {
            for (int dy = 0; dy < Zoom; ++dy)
            {
                for (int dx = 0; dx < Zoom; ++dx)
                {
                    const int toX = x + (column - box.left) * Zoom + dx;
                    const int toY = y + (row - box.top) * Zoom + dy;
                    std::copy_n(source.Pixel(column, row), 3, target.Pixel(toX, toY));
                }
            }
        }
    }
}

// What the picture needs of each scene: where the log is, its canvas and its corner.
struct Scene
{
    std::string_view name;
    std::int32_t placement;
    Render::Canvas canvas;
    std::int32_t x;
    std::int32_t y;
    // The log's rows, and the first of the messages sent: out of its window the log has room for 7 lines above the
    // screen's top edge, so it gets the last three messages.
    std::int32_t rows;
    std::size_t firstMessage;
};

constexpr std::array<Scene, 2> Scenes{{{.name = "fuera",
                                        .placement = 0,
                                        .canvas = Render::Canvas::LeftTop,
                                        .x = FreeX,
                                        .y = FreeY,
                                        .rows = 7,
                                        .firstMessage = 2},
                                       {.name = "ventana",
                                        .placement = 1,
                                        .canvas = Render::Canvas::Left,
                                        .x = WindowX,
                                        .y = WindowY,
                                        .rows = PictureRows,
                                        .firstMessage = 0}}};

class ChatWrapPicturesTest : public GoldenDataTest
{
protected:
    void SetUp() override
    {
        const std::optional<std::string> folder = Core::ReadEnvironmentVariable(PicturesVariable);
        if (!folder.has_value() || folder->empty())
            GTEST_SKIP() << PicturesVariable
                         << " no está: el test solo escribe las imágenes cuando se le pide la carpeta";
        const std::optional<std::filesystem::path> output = Core::PathFromUtf8(*folder);
        ASSERT_TRUE(output.has_value());
        m_output = *output;
        GoldenDataTest::SetUp();
        ASSERT_FALSE(HasFatalFailure());
        const std::optional<std::string> font = Core::ReadEnvironmentVariable(FontVariable);
        m_font = font.has_value() && !font->empty() ? std::filesystem::path(*font) : std::filesystem::path(DefaultFont);
        std::error_code error;
        ASSERT_TRUE(std::filesystem::is_regular_file(m_font, error)) << "falta la tipografía " << m_font;
        auto loaded = Tables::LoadGameData(m_dataRoot);
        ASSERT_TRUE(loaded.HasValue()) << loaded.Error();
        m_data = std::move(loaded).Value();
        std::filesystem::create_directories(m_output, error);
        ASSERT_FALSE(error) << error.message();
    }

    // The log's view, with the lines `cut` makes, filled as the HUD fills it on the game's screen; the lines wrap on
    // the left canvas's area, as MessageSinkOf measures them.
    Chat::ChatViews ViewOfTheLog(Render::Frame::SceneCanvas& canvas, const Scene& scene, Cut cut) const
    {
        Ui::ChatModes modes;
        modes.placement = scene.placement;
        Ui::ChatLogState log;
        log.rows = scene.rows;
        Render::Text::FontKind dcFont = Render::Text::FontKind::Normal;
        Render::Text::TextColors colors;
        const Ui::ChatMeasure measure{.measure = canvas.measure,
                                      .dcFont = dcFont,
                                      .screen =
                                          Render::ScreenLayout::For(canvas.screen).CanvasArea(Render::Canvas::Left)};
        FillTheLog(log, modes, measure, cut, scene.firstMessage);
        // The log draws only `rows` entries: more would push the oldest line out of the picture unseen.
        EXPECT_LE(log.entries.size(), static_cast<std::size_t>(scene.rows)) << scene.name;
        Ui::ChatLogFrame frame;
        frame.x = scene.x;
        frame.y = scene.y;
        const Render::CanvasScope onTheCanvas(canvas.sprites, scene.canvas);
        Chat::ChatViews views;
        views.log = Chat::FillTheChatLog(
            log, frame, modes,
            Chat::ChatLogDrawContext{
                .screen = canvas.sprites.Screen(), .measure = canvas.measure, .dcFont = dcFont, .textColors = colors},
            Chat::ChatLogDrawView{.mouseX = -100, .mouseY = -100, .texts = &*m_data.text});
        return views;
    }

    // The log, with the lines `cut` makes, drawn by its document over the black world. The picture comes from OpenGL's
    // reader.
    Image DrawTheLog(ParityTargets& targets, const Scene& scene, Cut cut) const
    {
        Chat::ChatViews views;
        static_cast<void>(
            targets.Draw([&](Render::Frame::SceneCanvas& canvas) { views = ViewOfTheLog(canvas, scene, cut); }));
        SkinDocuments documents(FullHd, FontsFromFile(m_font));
        const auto windows = documents.OpenWindows<GameGui::ChatWindows>();
        if (windows == nullptr)
            return Image(FullHd.width, FullHd.height);
        const Render::CanvasTransform on = Render::ScreenLayout::For(FullHd).Transform(scene.canvas);
        windows->Show(Chat::ChatLayer::Log, views, on);
        windows->Draw(Chat::ChatLayer::Log, on, documents.list);
        const std::vector<GuiPiece> pieces = PiecesOf(documents.list);
        const auto loaded = targets.Load(UploadedTo(documents.store));
        EXPECT_TRUE(loaded.HasValue()) << loaded.Error();
        const ParityPictures pictures =
            targets.Draw([&pieces](Render::Frame::SceneCanvas& canvas) { DrawAtTheGuisPoint(pieces, canvas); });
        const std::size_t expected =
            static_cast<std::size_t>(FullHd.width) * static_cast<std::size_t>(FullHd.height) * 3;
        if (pictures.openGl.size() != expected)
        {
            ADD_FAILURE() << "OpenGL's picture has " << pictures.openGl.size() << " bytes, not " << expected;
            return Image(FullHd.width, FullHd.height);
        }
        return FromTheReader(pictures.openGl, FullHd);
    }

    void WriteTheSheet(const std::array<Image, 4>& shots)
    {
        // shots: today and the fix, out of the window and in it.
        std::array<std::optional<Box>, 2> boxes;
        for (std::size_t scene = 0; scene < 2; ++scene)
        {
            const std::optional<Box> today = LitBox(shots[scene * 2]);
            const std::optional<Box> fixed = LitBox(shots[scene * 2 + 1]);
            ASSERT_TRUE(today.has_value() && fixed.has_value()) << "the log drew nothing: " << Scenes[scene].name;
            boxes[scene] = Union(*today, *fixed);
        }
        const auto cell = [&boxes](std::size_t scene)
        {
            const Box& box = *boxes[scene];
            return Core::PixelSize{(box.right - box.left + 1) * Zoom, (box.bottom - box.top + 1) * Zoom};
        };
        const int columnWidth = std::max(cell(0).width, cell(1).width);
        const int rowHeight = std::max(cell(0).height, cell(1).height);
        Image sheet(columnWidth * 2 + Gutter * 3, rowHeight * 2 + Gutter * 3, GutterGray);
        for (std::size_t scene = 0; scene < 2; ++scene)
        {
            for (std::size_t cut = 0; cut < 2; ++cut)
            {
                const int x = Gutter + static_cast<int>(cut) * (columnWidth + Gutter);
                const int y = Gutter + static_cast<int>(scene) * (rowHeight + Gutter);
                PasteZoomed(sheet, shots[scene * 2 + cut], *boxes[scene], x, y);
            }
        }
        WritePicturePng(m_output / "hoja.png", ToTheReader(sheet), Core::PixelSize{sheet.width, sheet.height});
    }

    std::filesystem::path m_output;
    std::filesystem::path m_font;
    Tables::GameData m_data;
};

TEST_F(ChatWrapPicturesTest, TheLogTodayAndWithTheFix)
{
    ParityTargets targets(FullHd);
    targets.Open(FontsFromFile(m_font));
    if (IsSkipped() || HasFatalFailure())
        return;
    std::array<Image, 4> shots{Image(1, 1), Image(1, 1), Image(1, 1), Image(1, 1)};
    for (std::size_t scene = 0; scene < Scenes.size(); ++scene)
    {
        shots[scene * 2] = DrawTheLog(targets, Scenes[scene], Cut::Original);
        shots[scene * 2 + 1] = DrawTheLog(targets, Scenes[scene], Cut::AtWords);
        const auto write = [&](std::string_view prefix, const Image& shot)
        {
            const std::string file = std::string(prefix) + "-" + std::string(Scenes[scene].name) + ".png";
            WritePicturePng(m_output / file, ToTheReader(shot), FullHd);
        };
        write("hoy", shots[scene * 2]);
        write("arreglo", shots[scene * 2 + 1]);
    }
    WriteTheSheet(shots);
    targets.Close();
}
} // namespace
} // namespace Client::Tests
