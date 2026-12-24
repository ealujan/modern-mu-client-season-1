#pragma once

#include "GameApi.h"
#include "Ui/OldControlViews.h"

#include <string>

// The scroll bar of a list as the template s1-barra-lista draws it (lista-vieja.rml): the guild's lists and the jewel
// mix's bundle list.
namespace Client::GameGui
{
struct ListBarFields
{
    int boxLeft = 0;
    int boxTop = 0;
    int boxWidth = 0;
    int boxHeight = 0;
    float arrowX = 0.0f;
    float upY = 0.0f;
    float downY = 0.0f;
    bool upPressed = false;
    bool downPressed = false;
    float trackX1 = 0.0f;
    float trackX2 = 0.0f;
    float trackTop = 0.0f;
    float track = 0.0f;
    float thumbX = 0.0f;
    float thumbWidth = 0.0f;
    float thumbTop = 0.0f;
    float thumbHeight = 0.0f;
    float tipY = 0.0f;
    // The blend of the box and the track's edges, which the game has at the point of the list.
    std::string fillMode{"alpha"};

    friend bool operator==(const ListBarFields&, const ListBarFields&) = default;
};

struct EachListBarField
{
    template <typename Bar, typename Visit> void operator()(Bar& shown, const ListBarFields& view, Visit& visit) const
    {
        visit("boxLeft", shown.boxLeft, view.boxLeft);
        visit("boxTop", shown.boxTop, view.boxTop);
        visit("boxWidth", shown.boxWidth, view.boxWidth);
        visit("boxHeight", shown.boxHeight, view.boxHeight);
        visit("arrowX", shown.arrowX, view.arrowX);
        visit("upY", shown.upY, view.upY);
        visit("downY", shown.downY, view.downY);
        visit("upPressed", shown.upPressed, view.upPressed);
        visit("downPressed", shown.downPressed, view.downPressed);
        visit("trackX1", shown.trackX1, view.trackX1);
        visit("trackX2", shown.trackX2, view.trackX2);
        visit("trackTop", shown.trackTop, view.trackTop);
        visit("track", shown.track, view.track);
        visit("thumbX", shown.thumbX, view.thumbX);
        visit("thumbWidth", shown.thumbWidth, view.thumbWidth);
        visit("thumbTop", shown.thumbTop, view.thumbTop);
        visit("thumbHeight", shown.thumbHeight, view.thumbHeight);
        visit("tipY", shown.tipY, view.tipY);
        visit("fillMode", shown.fillMode, view.fillMode);
    }
};

// The list's places as 0x461890 left them, the sums as the x87 does them.
[[nodiscard]] GAME_API ListBarFields ListBarFieldsOf(const Ui::OldListFrame& frame);
} // namespace Client::GameGui
