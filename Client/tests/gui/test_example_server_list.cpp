#include "Core/PixelSize.h"
#include "Data/Textures/Texture.h"
#include "FrontEnd/LoginViews.h"
#include "FrontEnd/LoginWindow.h"
#include "FrontEnd/ServerListModel.h"
#include "FrontEnd/ServerListWindow.h"
#include "Gui/LoginWindows.h"
#include "Gui/SkinFiles.h"
#include "Render/CanvasTransform.h"
#include "Render/ScreenLayout.h"
#include "Ui/Widget.h"
#include "gui/support/ExampleArt.h"
#include "gui/support/ExampleSkin.h"
#include "gui/support/ExampleWindow.h"
#include "support/GuiScenes.h"
#include "support/ScopedInterfaceScale.h"
#include "support/SkinDocuments.h"

#include <glm/ext/vector_float2.hpp>
#include <glm/ext/vector_float4.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// The example skin's servers (servidores.rml): what the states of the ported game, in test_example_front_end.cpp, do
// not have. How full a server is, and the longest list.
namespace Client::GameGui
{
namespace
{
constexpr Core::PixelSize FullHdScreen{1920, 1080};
constexpr std::array Screens{Core::PixelSize{1024, 768}, Core::PixelSize{1280, 720}, FullHdScreen,
                             Core::PixelSize{2560, 1440}};
constexpr std::string_view LoadPicture = "servidor-carga.png";
constexpr std::string_view MarkPicture = "grupo-marca.png";
// RmlUi moves an animation a tenth of a second in a frame at most, and a line grows in less than ten.
constexpr int UntilTheLinesStop = 10;

struct ServersScreen
{
    explicit ServersScreen(Core::PixelSize screen, const Gui::ISkinFiles* files = nullptr)
        : skin(screen, Tests::SkinDocuments::FakeLetters, files, std::string(Example)),
          windows(skin.OpenWindows<LoginWindows>()),
          canvas(Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene))
    {
    }

    // `view` after so many frames of a tenth of a second.
    [[nodiscard]] DrawnWindow Draw(const FrontEnd::ServerListView& view, int tenths = 1)
    {
        for (int frame = 0; frame < tenths; ++frame)
        {
            skin.clock.Advance(std::chrono::milliseconds(100));
            windows->servers->Show(view, canvas);
            skin.list.ClearCommands();
            windows->servers->Draw(canvas, skin.list);
        }
        return ReadTheList(skin, canvas, {}, art);
    }

    [[nodiscard]] Box PlaceOf(std::string_view zone, int index) const
    {
        const std::optional<Ui::Rect> place = windows->servers->Zones()(zone, index);
        EXPECT_TRUE(place.has_value()) << zone << " " << index;
        return place ? BoxOf(*place, canvas) : Box{};
    }

    // The pieces of `drawn` that are `picture`, a file of the skin's.
    [[nodiscard]] std::vector<DrawnPiece> Of(const DrawnWindow& drawn, std::string_view picture) const
    {
        const std::optional<Data::Textures::Texture> file = ExampleArtOf(ExampleRoot() / picture);
        std::vector<DrawnPiece> pieces;
        std::ranges::copy_if(drawn.art, std::back_inserter(pieces),
                             [this, &file](const DrawnPiece& piece)
                             {
                                 const auto texture = skin.store.Find(*piece.texture);
                                 return texture.has_value() && file.has_value() &&
                                        IsThePicture(texture->texture, *file);
                             });
        return pieces;
    }

    // How much of its line the only server's load lights: the whole one lies dim under it.
    [[nodiscard]] float Lit(const DrawnWindow& drawn) const
    {
        constexpr float Dim = 0.5f;
        float whole = 0.0f;
        float lit = 0.0f;
        for (const DrawnPiece& piece : Of(drawn, LoadPicture))
            (piece.color.a < Dim ? whole : lit) += piece.seen.Width();
        EXPECT_GT(whole, 0.0f);
        return lit / whole;
    }

    // Before the windows, which close in them.
    Tests::SkinDocuments skin;
    std::unique_ptr<LoginWindows> windows;
    Render::CanvasTransform canvas;
    std::vector<Data::Textures::Texture> art = ExampleArt();
};

// `groups` groups, the one at `chosen` with a server for each of `loads`, in the middle of `screen`.
FrontEnd::ServerListView ListOf(Core::PixelSize screen, std::size_t groups, int chosen, std::span<const int> loads)
{
    constexpr int DescriptionHeight = 60;
    const Core::PixelSize area = Render::ScreenLayout::For(screen).Grown(Render::Canvas::Scene).area;
    const Ui::Rect window = FrontEnd::LayoutServerList(area, DescriptionHeight, loads.size()).window;
    FrontEnd::ServerListView view;
    view.left = window.x;
    view.top = window.y;
    const Ui::Rect login = FrontEnd::LayoutLogin(area).window;
    view.loginMiddle = login.y + login.height / 2;
    view.descriptionHeight = DescriptionHeight;
    view.chosen = chosen;
    view.mostServers = static_cast<std::int32_t>(loads.size());
    view.descriptionShown = true;
    view.description = {"Un servidor para los que recién empiezan", "y para los que vuelven"};
    view.groups.resize(groups);
    for (auto& group : view.groups)
        group.label = "Valhalla";
    for (std::size_t row = 0; row < loads.size(); ++row)
    {
        view.servers.push_back({.button = {},
                                .row = static_cast<std::int32_t>(row),
                                .nonPvp = true,
                                .name = std::format("Valhalla-{}", row + 1),
                                .loadText = "Libre",
                                .load = loads[row]});
    }
    return view;
}

// The color of what the skin says of a server with that load.
glm::vec4 ColorOfTheState(ServersScreen& screen, int load)
{
    const std::array loads{load};
    const DrawnWindow drawn = screen.Draw(ListOf(FullHdScreen, 1, 0, loads));
    const std::vector<DrawnPiece> texts = TextsIn(drawn, screen.PlaceOf("server", 0));
    EXPECT_FALSE(texts.empty());
    return texts.empty() ? glm::vec4{}
                         : std::ranges::max(texts, {}, [](const DrawnPiece& text) { return text.box.right; }).color;
}

TEST(ExampleServerListTest, ALineIsLitAsFarAsItsServersLoad)
{
    for (const int load : {0, 25, 50, 100})
    {
        SCOPED_TRACE(load);
        ServersScreen screen(FullHdScreen);
        ASSERT_NE(screen.windows, nullptr);
        const std::array loads{load};
        const DrawnWindow drawn = screen.Draw(ListOf(FullHdScreen, 1, 0, loads), UntilTheLinesStop);
        EXPECT_NEAR(screen.Lit(drawn), static_cast<float>(load) / 100.0f, 0.01f);
    }
}

TEST(ExampleServerListTest, TheLinesGrowEachTimeAGroupIsChosen)
{
    constexpr float Whole = 1.0f;
    constexpr float Near = 0.01f;
    ServersScreen screen(FullHdScreen);
    ASSERT_NE(screen.windows, nullptr);
    const std::array loads{100};
    FrontEnd::ServerListView view = ListOf(FullHdScreen, 2, 0, loads);
    for (int choice = 0; choice < 3; ++choice)
    {
        SCOPED_TRACE(choice);
        EXPECT_LT(screen.Lit(screen.Draw(view)), Whole / 2.0f);
        EXPECT_NEAR(screen.Lit(screen.Draw(view, UntilTheLinesStop)), Whole, Near);
        view.chosenFlip = !view.chosenFlip;
    }
}

// Green, amber and red, as the line's own end is.
TEST(ExampleServerListTest, TheStateHasTheColorOfTheLoad)
{
    ServersScreen screen(FullHdScreen);
    ASSERT_NE(screen.windows, nullptr);
    const glm::vec4 green = ColorOfTheState(screen, 0);
    const glm::vec4 amber = ColorOfTheState(screen, 50);
    const glm::vec4 red = ColorOfTheState(screen, 80);
    EXPECT_EQ(ColorOfTheState(screen, 49), green);
    EXPECT_EQ(ColorOfTheState(screen, 79), amber);
    EXPECT_EQ(ColorOfTheState(screen, 100), red);
    EXPECT_GT(green.g, green.r);
    EXPECT_GT(amber.g, red.g);
    EXPECT_GT(red.r, red.g);
}

// The mark on the bracket is at the chosen group's height, between it and the servers, in either column.
TEST(ExampleServerListTest, TheMarkIsBesideTheChosenGroup)
{
    constexpr std::size_t Groups = 20;
    constexpr std::size_t FirstOfTheRight = 10;
    std::vector<int> loads(1, 0);
    for (const std::size_t servers : {std::size_t{1}, FrontEnd::ServersPerGroup})
    {
        loads.resize(servers);
        ServersScreen screen(FullHdScreen);
        ASSERT_NE(screen.windows, nullptr);
        for (std::size_t chosen = 0; chosen < Groups; ++chosen)
        {
            SCOPED_TRACE(std::format("{} of {} servers", chosen, servers));
            const auto index = static_cast<int>(chosen);
            const DrawnWindow drawn = screen.Draw(ListOf(FullHdScreen, Groups, index, loads));
            const std::vector<DrawnPiece> marks = screen.Of(drawn, MarkPicture);
            ASSERT_EQ(marks.size(), 1u);
            const glm::vec2 mark = MiddleOf(marks[0].box);
            const Box group = screen.PlaceOf("group", index);
            EXPECT_NEAR(mark.y, MiddleOf(group).y, HalfAPixel);
            if (chosen < FirstOfTheRight)
            {
                EXPECT_GT(mark.x, group.right);
                EXPECT_LT(mark.x, screen.PlaceOf("server", 0).left);
            }
            else
            {
                EXPECT_LT(mark.x, group.left);
                EXPECT_GT(mark.x, screen.PlaceOf("server", static_cast<int>(servers) - 1).right);
            }
        }
    }
}

// As many groups and servers as the game shows: each one inside the screen, over no other and with its whole texts.
TEST(ExampleServerListTest, TheLongestListsTextsAndButtonsFit)
{
    const std::vector<int> loads(FrontEnd::ServersPerGroup, 100);
    Tests::GuiSkins longer;
    longer.Append("portada.rcss", std::string(LongerTexts));
    const auto expectItFits = [&loads](Core::PixelSize size, const Gui::ISkinFiles* files)
    {
        SCOPED_TRACE(std::format("{} x {}, {}", size.width, size.height, files == nullptr ? "its" : "longer"));
        ServersScreen screen(size, files);
        ASSERT_NE(screen.windows, nullptr);
        const DrawnWindow drawn = screen.Draw(ListOf(size, FrontEnd::GroupButtonCount, 0, loads));
        std::vector<Box> places;
        for (std::size_t group = 0; group < FrontEnd::GroupButtonCount; ++group)
            places.push_back(screen.PlaceOf("group", static_cast<int>(group)));
        for (std::size_t server = 0; server < loads.size(); ++server)
            places.push_back(screen.PlaceOf("server", static_cast<int>(server)));
        places.push_back(screen.PlaceOf("description", -1));
        const glm::vec2 end =
            screen.canvas.ToReference({static_cast<float>(size.width), static_cast<float>(size.height)});
        const glm::vec2 start = screen.canvas.ToReference({});
        ExpectApartInside(places, {start.x, start.y, end.x, end.y});
        ExpectTextsInTheirBoxes(drawn);
        ExpectTextsApart(drawn);
    };
    for (const Core::PixelSize size : Screens)
    {
        expectItFits(size, nullptr);
        expectItFits(size, &longer);
    }
    for (const int percent : {75, 150, 200})
    {
        SCOPED_TRACE(percent);
        const Tests::ScopedInterfaceScale scale(percent);
        expectItFits(FullHdScreen, &longer);
    }
}
} // namespace
} // namespace Client::GameGui
