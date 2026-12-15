#pragma once

#include "Ui/FriendWindowViews.h"
#include "Ui/OldControlViews.h"

#include <cstdint>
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
// The 3D portrait's box, which the game puts (OldPortraitPart::base); the portrait itself stays 3D.
struct PortraitBoxView
{
    bool shown = false;
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t width = 0;
    std::int32_t height = 0;
};

// 0x499d60: the body's bar and rows, the black of the buttons' row (up to the portrait with one, and a line on its
// side), the black of the header's row with the sender, the date and the time, and the five buttons.
struct LetterReadView
{
    OldListFrame bodyFrame;
    std::vector<OldText> body;
    float left = 0.0f;
    float width = 0.0f;
    float buttonsWidth = 0.0f; // up to the portrait, or all of the inner area
    float buttonsLineTop = 0.0f;
    float buttonsBarTop = 0.0f;
    bool portraitSide = false; // the line on the portrait's side
    float portraitLineLeft = 0.0f;
    float headerLineTop = 0.0f;
    float headerTop = 0.0f;
    OldText header;
    std::vector<OldButtonView> buttons;
    PortraitBoxView portrait;
};

// 0x498480: the black of the two rows and their lines, the black and the line of the buttons, the 1000 and the 1005
// right-aligned in the 1000's width, the three EDITs and the buttons.
struct LetterWriteView
{
    float left = 0.0f;
    float width = 0.0f;
    float headerLine1Top = 0.0f;
    float headerLine2Top = 0.0f;
    float headerTop = 0.0f;
    float bottomTop = 0.0f;
    OldBoxedText toLabel;
    OldBoxedText subjectLabel;
    EditFieldView to;
    EditFieldView subject;
    EditFieldView body;
    std::vector<OldButtonView> buttons;
    PortraitBoxView portrait;
};
} // namespace Client::Ui
