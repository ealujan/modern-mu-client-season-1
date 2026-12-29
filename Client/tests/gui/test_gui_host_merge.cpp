#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "Gui/GuiHost.h"
#include "Gui/GuiModel.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/Frame/SceneText.h"
#include "Render/GuiDrawList.h"
#include "Render/ReferenceScreen.h"
#include "Render/ScreenLayout.h"
#include "Render/TextureSlot.h"
#include "support/SkinDocuments.h"

#include <glm/common.hpp>
#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// A window whose document joins its draws (`<body mu-merge="true">`), against the same document without it: the same
// triangles, each over those that it covered, in fewer commands, and nothing left in the list when it goes.
namespace Client::Gui
{
namespace
{
constexpr Core::PixelSize FullHd{1920, 1080};
constexpr std::string_view Joined = "mu-merge=\"true\"";

// The test skin propia, whose letters are of its folder, with one document more.
class WithOneMore final : public ISkinFiles
{
public:
    explicit WithOneMore(std::string text) : document(std::move(text)) {}

    [[nodiscard]] std::optional<std::string> Read(std::string_view path) const override
    {
        return path == Path ? std::optional(document) : m_files.Read(path);
    }

    [[nodiscard]] std::optional<std::int64_t> Stamp(std::string_view path) const override
    {
        return path == Path ? std::optional<std::int64_t>(0) : m_files.Stamp(path);
    }

    [[nodiscard]] bool HasFolder(std::string_view path) const override
    {
        return m_files.HasFolder(path);
    }

    std::string document;

private:
    static constexpr std::string_view Path = "skins/propia/juntas.rml";

    FolderSkinFiles m_files{std::filesystem::path(MU_CLIENT_GUI_DATA_DIR)};
};

// A document of propia with `rules`, whose body has `attribute` and `content`.
std::string DocumentOf(std::string_view attribute, std::string_view rules, std::string_view content)
{
    std::string document = "<rml><head><link type=\"text/rcss\" href=\"propia.rcss\"/><style>"
                           "body { width: 640dp; height: 480dp; } "
                           "div, img, mu-rect, mu-names { position: absolute; display: block; font-family: Lato; "
                           "font-size: 12dp; color: white; } ";
    document += rules;
    document += "</style></head><body data-model=\"juntas\" ";
    document += attribute;
    document += ">";
    document += content;
    document += "</body></rml>";
    return document;
}

// Plates with a text, some over another, a picture, a text that is cut and, in the middle, a rectangle in the ported
// 2D's blend, which is not joined.
std::string PlatesWith(std::string_view attribute)
{
    return DocumentOf(attribute,
                      "div { width: 60dp; height: 16dp; background-color: #203040c0; } "
                      ".corta { width: 20dp; overflow: hidden; white-space: nowrap; clip: always; }",
                      "<div style=\"left: 10dp; top: 10dp\">Zorzal</div>"
                      "<div style=\"left: 100dp; top: 10dp\">Tero</div>"
                      "<div style=\"left: 120dp; top: 14dp\">Hornero</div>"
                      "<img style=\"left: 130dp; top: 12dp\" src=\"cuadro.png\"/>"
                      "<div class=\"corta\" style=\"left: 200dp; top: 10dp\">Quebracho</div>"
                      "<mu-rect style=\"left: 20dp; top: 14dp; width: 100dp; height: 8dp\" mode=\"alpha\" "
                      "color=\"1 0 0 0.5\"/>"
                      "<div style=\"left: 30dp; top: 12dp\">Tacuara</div>"
                      "<div style=\"left: 300dp; top: 10dp\">Calandria</div>");
}

// A window over `files`, and what it draws.
struct OneWindow
{
    explicit OneWindow(const WithOneMore& files, Core::PixelSize screen = FullHd,
                       Render::Frame::RasterizerFactory letters = Tests::SkinDocuments::FakeLetters)
        : documents(screen, std::move(letters), &files, "propia")
    {
        model.Bind("first", &first);
        model.Bind("second", &second);
        model.Bind("letters", &letterShare);
        auto opened = documents.host->Open("juntas", model);
        EXPECT_TRUE(opened.HasValue()) << (opened.HasValue() ? "" : opened.Error());
        window = opened.HasValue() ? opened.Value() : WindowId{};
    }

    void Draw()
    {
        documents.list.ClearCommands();
        documents.host->Update();
        documents.host->Render(window, Render::ScreenLayout::For(documents.screenOf).Transform(Render::Canvas::Center),
                               documents.list);
    }

    // Before the documents, which close their windows first.
    std::string first;
    std::string second;
    float letterShare = 0.75f;
    GuiModel model{"juntas"};
    Tests::SkinDocuments documents;
    WindowId window{};
};

struct Triangle
{
    std::array<glm::vec2, 3> corners{};
    std::array<glm::vec4, 3> colors{};
    std::array<glm::vec2, 3> uvs{};
    std::optional<Render::TextureSlot> texture;
    std::optional<Render::GuiScissor> scissor;
    Render::GuiBlend blend = Render::GuiBlend::Premultiplied;

    friend bool operator==(const Triangle&, const Triangle&) = default;
};

std::vector<Triangle> TrianglesOf(const Render::GuiDrawList& list)
{
    std::vector<Triangle> triangles;
    for (const Render::GuiDrawCommand& command : list.Commands())
    {
        const auto vertices = list.Vertices(command.mesh);
        const auto indices = list.Indices(command.mesh);
        for (std::size_t first = 0; first + 3 <= indices.size(); first += 3)
        {
            Triangle triangle{.texture = command.texture, .scissor = command.scissor, .blend = command.blend};
            for (std::size_t corner = 0; corner < 3; ++corner)
            {
                const Render::GuiVertex& vertex = vertices[indices[first + corner]];
                triangle.corners[corner] = vertex.position + command.translation;
                triangle.colors[corner] = vertex.color;
                triangle.uvs[corner] = vertex.uv;
            }
            triangles.push_back(triangle);
        }
    }
    return triangles;
}

// Whether the boxes of two triangles share a pixel of FullHd. The ported 2D's y counts up from the screen's bottom, and
// is negated.
bool Overlap(const Triangle& one, const Triangle& other)
{
    const auto boxOf = [](const Triangle& triangle)
    {
        const auto cornerOf = [&triangle](std::size_t at)
        {
            const glm::vec2 corner = triangle.corners[at];
            return Render::UsesSpriteSpace(triangle.blend)
                       ? glm::vec2{corner.x, static_cast<float>(FullHd.height) + corner.y}
                       : corner;
        };
        return std::pair{glm::min(cornerOf(0), glm::min(cornerOf(1), cornerOf(2))),
                         glm::max(cornerOf(0), glm::max(cornerOf(1), cornerOf(2)))};
    };
    const auto [least, most] = boxOf(one);
    const auto [otherLeast, otherMost] = boxOf(other);
    return least.x < otherMost.x && otherLeast.x < most.x && least.y < otherMost.y && otherLeast.y < most.y;
}

// The texels under each square of the list's textured commands, as their slots hold them now: what drawing it shows.
std::vector<std::vector<std::uint8_t>> TexelsOf(Tests::SkinDocuments& documents)
{
    constexpr std::size_t Channels = 4;
    std::vector<std::vector<std::uint8_t>> squares;
    const std::vector<Triangle> triangles = TrianglesOf(documents.list);
    for (std::size_t at = 0; at + 2 <= triangles.size(); at += 2)
    {
        const Triangle& triangle = triangles[at];
        const auto loaded = triangle.texture ? documents.store.Find(*triangle.texture) : std::nullopt;
        if (!loaded)
            continue;
        const Data::Textures::Texture& page = loaded->texture;
        const glm::vec2 size{static_cast<float>(page.textureWidth), static_cast<float>(page.textureHeight)};
        const glm::vec2 least =
            glm::round(glm::min(triangle.uvs[0], glm::min(triangle.uvs[1], triangle.uvs[2])) * size);
        const glm::vec2 most = glm::round(glm::max(triangle.uvs[0], glm::max(triangle.uvs[1], triangle.uvs[2])) * size);
        std::vector<std::uint8_t> texels;
        for (auto row = static_cast<std::size_t>(least.y); row < static_cast<std::size_t>(most.y); ++row)
        {
            const auto* start = page.pixels.data() + row * static_cast<std::size_t>(page.textureWidth) * Channels;
            texels.insert(texels.end(), start + static_cast<std::size_t>(least.x) * Channels,
                          start + static_cast<std::size_t>(most.x) * Channels);
        }
        squares.push_back(std::move(texels));
    }
    return squares;
}

std::vector<Render::GuiMeshId> MeshesOf(const Render::GuiDrawList& list)
{
    std::vector<Render::GuiMeshId> meshes;
    for (const Render::GuiDrawCommand& command : list.Commands())
        meshes.push_back(command.mesh);
    return meshes;
}

void ExpectReleased(const std::vector<Render::GuiMeshId>& meshes, const Render::GuiDrawList& list)
{
    EXPECT_FALSE(meshes.empty());
    for (const Render::GuiMeshId mesh : meshes)
        EXPECT_TRUE(list.Vertices(mesh).empty());
}

// On a canvas that starts away from the screen's corner. One window at a time: the process has one RmlUi.
TEST(GuiHostMergeTest, AJoinedWindowDrawsTheSameTrianglesInTheirOrder)
{
    const auto drawnWith = [](std::string_view attribute)
    {
        const WithOneMore files(PlatesWith(attribute));
        OneWindow window(files);
        window.Draw();
        return std::pair{TrianglesOf(window.documents.list), window.documents.list.Commands().size()};
    };
    const auto [apart, apartCommands] = drawnWith("");
    const auto [joined, joinedCommands] = drawnWith(Joined);
    EXPECT_LT(joinedCommands, apartCommands);
    ASSERT_EQ(joined.size(), apart.size());
    std::vector<std::size_t> places;
    std::vector<bool> taken(joined.size(), false);
    for (const Triangle& triangle : apart)
    {
        std::size_t place = 0;
        while (place < joined.size() && (taken[place] || joined[place] != triangle))
            ++place;
        ASSERT_LT(place, joined.size()) << "the joined window lacks the triangle " << places.size();
        taken[place] = true;
        places.push_back(place);
    }
    for (std::size_t over = 0; over < apart.size(); ++over)
    {
        for (std::size_t under = 0; under < over; ++under)
        {
            EXPECT_TRUE(!Overlap(apart[under], apart[over]) || places[under] < places[over])
                << under << " is drawn over " << over;
        }
    }
}

// RCSS's transform on a draw in the ported 2D's blend: it goes with a move, and with a turn or a scale it stays.
TEST(GuiHostMergeTest, APortedDrawFollowsOnlyAMove)
{
    const auto cornerWith = [](std::string_view transform)
    {
        const std::string rules = std::format("mu-rect {{ transform: {}; }}", transform);
        const WithOneMore files(DocumentOf("", rules,
                                           "<mu-rect style=\"left: 20dp; top: 14dp; width: 100dp; height: 8dp\" "
                                           "mode=\"alpha\" color=\"1 0 0 0.5\"/>"));
        OneWindow window(files, Render::ReferenceScreen);
        window.Draw();
        const auto commands = window.documents.list.Commands();
        EXPECT_EQ(commands.size(), 1u);
        return commands.empty()
                   ? glm::vec2(0.0f)
                   : window.documents.list.Vertices(commands[0].mesh)[0].position + commands[0].translation;
    };
    const glm::vec2 still = cornerWith("none");
    EXPECT_EQ(cornerWith("translateX(10dp)"), still + glm::vec2(10.0f, 0.0f));
    EXPECT_EQ(cornerWith("translateX(10dp) rotate(90deg)"), still);
    EXPECT_EQ(cornerWith("scale(2)"), still);
}

TEST(GuiHostMergeTest, OnlyTheValueTrueJoins)
{
    const auto commandsWith = [](std::string_view attribute)
    {
        const WithOneMore files(PlatesWith(attribute));
        OneWindow window(files);
        window.Draw();
        return window.documents.list.Commands().size();
    };
    const std::size_t apart = commandsWith("");
    EXPECT_EQ(commandsWith("mu-merge=\"false\""), apart);
    EXPECT_LT(commandsWith(Joined), apart);
}

TEST(GuiHostMergeTest, AJoinedWindowThatClosesLeavesNoMesh)
{
    const WithOneMore files(PlatesWith(Joined));
    OneWindow window(files);
    window.Draw();
    const std::vector<Render::GuiMeshId> meshes = MeshesOf(window.documents.list);
    window.documents.host->Close(window.window);
    ExpectReleased(meshes, window.documents.list);
}

// A skin's author who takes the attribute away and saves.
TEST(GuiHostMergeTest, AWindowThatNoLongerJoinsLeavesNoMesh)
{
    WithOneMore files(PlatesWith(Joined));
    OneWindow window(files);
    window.Draw();
    const std::vector<Render::GuiMeshId> meshes = MeshesOf(window.documents.list);
    files.document = PlatesWith("");
    ASSERT_TRUE(window.documents.host->Reopen(window.window).HasValue());
    window.Draw();
    EXPECT_FALSE(window.documents.list.Commands().empty());
    ExpectReleased(meshes, window.documents.list);
}

// test_gui_host's LettersDrawnBeforeAPageIsMadeAgainStayInTheirSlot inside one window: the draws that are joined are
// not in the list yet when the font's page is made again, and RmlUi releases the old one there and then.
TEST(GuiHostMergeTest, JoinedLettersStayInTheirPageWhenItIsMadeAgain)
{
    const auto texelsWith = [](std::string_view attribute)
    {
        const WithOneMore files(
            DocumentOf(attribute, "", "<mu-names data-attr-labels=\"first\"/><mu-names data-attr-labels=\"second\"/>"));
        OneWindow window(files);
        window.first = "a\tnormal\t10\t10\tBudge";
        window.second = "a\tnormal\t10\t40\tBlade";
        window.model.Changed("first");
        window.model.Changed("second");
        window.Draw();
        window.second = "a\tnormal\t10\t40\tPoción";
        window.model.Changed("second");
        window.Draw();
        return TexelsOf(window.documents);
    };
    const std::vector<std::vector<std::uint8_t>> apart = texelsWith("");
    ASSERT_EQ(apart.size(), std::string_view("BudgePocion").size());
    EXPECT_TRUE(texelsWith(Joined) == apart) << "a letter is drawn from another page";
}

// The names whose size changes ask for their new letters before the first is made, as the new names do: a page made
// again after that would make them all again in the next frame.
TEST(GuiHostMergeTest, NamesOfAnotherSizeAreMadeOnce)
{
    const WithOneMore files(DocumentOf("", "", "<mu-names data-attr-letters=\"letters\" data-attr-labels=\"first\"/>"));
    OneWindow window(files);
    window.first = "a\tnormal\t10\t10\tBudge\na\tnormal\t10\t40\tPoción\na\tnormal\t10\t70\tÑandú";
    window.model.Changed("first");
    window.Draw();
    window.letterShare = 1.5f;
    window.model.Changed("letters");
    window.Draw();
    const std::vector<Render::GuiMeshId> meshes = MeshesOf(window.documents.list);
    EXPECT_FALSE(meshes.empty());
    window.Draw();
    EXPECT_EQ(MeshesOf(window.documents.list), meshes);
}
} // namespace
} // namespace Client::Gui
