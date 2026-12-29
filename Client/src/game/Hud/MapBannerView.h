#pragma once

#include <functional>
#include <string>

// The map name banner as plain data (interface step 6, family 10): what 0x65dd70 draws, filled by FillTheMapBanner.
namespace Client::Hud
{
struct MapBannerView
{
    bool shown = false;
    // "Data/Interface/loren.tga": the last image that loaded; empty if none did.
    std::string image;
    // The name of the map it shows (Text.bmd's, as the party window reads it), for a skin that writes it.
    std::string name;
    float opacity = 0.0f;
    // Pixels of the Hud canvas's area.
    float left = 0.0f;
    float top = 0.0f;

    friend bool operator==(const MapBannerView&, const MapBannerView&) = default;
};

// What the HUD asks of the banner's document, which it cannot name (game/Gui is above it). Without it, no banner.
struct MapBannerPorts
{
    // The view at stage 19, shown or not.
    std::function<void(const MapBannerView&)> show;
};
} // namespace Client::Hud
