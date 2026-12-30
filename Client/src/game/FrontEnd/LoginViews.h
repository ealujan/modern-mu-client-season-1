#pragma once

#include "Render/PackedColor.h"
#include "Ui/Button.h"
#include "Ui/EditView.h"

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// What the login's windows hold for a frame, each filled at the point of the frame where the window is drawn today
// (front end Task 3): plain structs with no RmlUi type in them, texts in UTF-8 and a
// button's state as a kind. The password is only its asterisks. The windows keep their steps, their buttons and their
// text fields; the windows' documents show these.
namespace Client::FrontEnd
{
// Which of the two EDITs has the Windows focus.
enum class LoginFocus : std::uint8_t
{
    Account,
    Password,
};

struct LoginView
{
    std::int32_t left = 0, top = 0; // LayoutLogin's corner: the anchor
    Ui::EditView account, password; // the password's text is its asterisks
    LoginFocus focus = LoginFocus::Account;
    Ui::ButtonView ok, cancel;
    std::string accountLabel, passwordLabel, title; // 450, 451 and LoginTitle
};

struct ServerButtonView
{
    Ui::ButtonView button;
    std::int32_t row = 0; // its place in the chosen group's list, from 0
    std::int32_t loadWidth = 0;
    bool nonPvp = false; // the label's colour is the yellow of a server without PvP
    std::string name;    // the label without its marks: the group's name, with its number if the group has more
    std::string loadText;
    std::int32_t load = 0; // of 100
};

// A piece of server_deco_all (0x647260), in pixels: where it lands and which part of the art it is.
struct ServerFramePiece
{
    std::int32_t left = 0, top = 0, width = 0, height = 0, u = 0, v = 0;
    std::int32_t line = 0; // the description line it goes with: the left column's 0, the right one's 1
};

struct ServerListView
{
    std::int32_t left = 0, top = 0, descriptionHeight = 0; // LayoutServerList's corner; DescriptionHeight
    std::int32_t serversTop = 0;  // the first server button's y from the corner: 0x6456c0 moves it up with 10 or more
    std::int32_t loginMiddle = 0; // the y of the middle of LayoutLogin's window, which takes the list's place
    std::int32_t chosen = -1;     // the chosen group's place among the buttons, or -1
    bool chosenFlip = false;      // turns over each time a group is chosen, so that a skin starts its animation again
    std::int32_t mostServers = 0; // how many the group with the most shows: a list that keeps their room does not move
    bool descriptionShown = false;
    bool anyDescription = false; // whether some group of the list has `description` or `groupTwenty`
    std::vector<std::string> description;
    std::vector<Ui::ButtonView> groups;
    std::vector<ServerButtonView> servers;
    std::vector<ServerFramePiece> frame;
    std::vector<std::string> groupTwenty;   // the three texts of group 20, or none
    Render::PackedColor groupTwentyColor{}; // the last label's (Q-C83)
};

struct CreditsName
{
    std::int32_t left = 0, width = 0; // the column in the 640 x 480 design, and its box in pixels
    std::string text;
};

struct CreditsView
{
    float scaleX = 1.0f, scaleY = 1.0f; // exact (BindExact)
    std::int32_t decoLeft = 0, decoTop = 0;
    std::uint8_t illustration = 0; // the pair of halves shown (im<n + 1>_1 and _2)
    std::uint8_t illustrationAlpha = 0;
    std::string title, role;
    std::vector<CreditsName> names;
    std::array<std::uint8_t, 3> barAlphas{};
    Ui::ButtonView close;
};

struct EscapeView
{
    std::int32_t left = 0, top = 0, height = 0;
    std::array<Ui::ButtonView, 4> buttons; // quit, another server, options, close
    bool anotherServer = false;            // the second one is enabled (the selection's)
};

// The login's bottom texts and the version. A text is absent when the game has none (an empty text is still drawn).
struct LoginTextsView
{
    std::optional<std::string> left, right, version;
    std::int32_t leftX = 0; // the left text's x, in the center canvas' design
    // The two texts' y, in the center canvas' design, the rows down to the version's included. One value for both: the
    // texts share a font height, so the right one's equals the left one's.
    std::int32_t textsTop = 0;
    std::int32_t versionTop = 0; // the version's y, in the left canvas' design
};
} // namespace Client::FrontEnd
