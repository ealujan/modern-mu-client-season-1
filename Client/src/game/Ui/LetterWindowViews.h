#pragma once

#include "Ui/FriendWindowViews.h"
#include "Ui/OldControlViews.h"

#include <optional>
#include <string>
#include <vector>

// The chat with a friend, the letters' windows, the window list and the bar's friends icons as plain data (interface
// step 6, social Task 7): what their draws read of the game at the point where they draw, with the writes in their
// order done by the fill. Texts in UTF-8; the looks are kinds.
namespace Client::Ui
{
// 0x460550's row of the chat: the speaker with ": " and the text after it, each with the colors it was drawn in. The
// kind is `sistema` (no speaker) or `miembro`.
struct ChatLineView
{
    std::string kind;
    OldText name;
    OldText text;
};

// 0x491ba0(x, y, h): the line between two lists.
struct ListSeparatorView
{
    float left = 0.0f;
    float top = 0.0f;
    float height = 0.0f;
};

// A palette 2 line and the black bar under (or over) it, at the same left and width.
struct LineAndBarView
{
    float left = 0.0f;
    float width = 0.0f;
    float lineTop = 0.0f;
    float barTop = 0.0f;
};

// 0x493fc0.
struct ChatWindowView
{
    OldListFrame linesFrame;
    std::vector<ChatLineView> lines;
    std::optional<FriendListView> members;
    std::optional<FriendListView> invites;
    std::optional<ListSeparatorView> invitesSeparator;
    std::optional<ListSeparatorView> membersSeparator;
    LineAndBarView bottom;
    OldButtonView inviteButton;
    OldButtonView sendButton;
    bool sendShown = false;
    EditFieldView field;
};
} // namespace Client::Ui
