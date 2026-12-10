#include "Ui/SpikeSwitch.h"

#include <array>
#include <cstdint>
#include <string>

namespace Client::Ui
{
SpikeSeen& SpikeSeenNow()
{
    static SpikeSeen seen;
    return seen;
}

SpikeBar& SpikeBarNow()
{
    static SpikeBar bar;
    return bar;
}

SpikeInventory& SpikeInventoryNow()
{
    static SpikeInventory inventory;
    return inventory;
}

SpikeCharacter& SpikeCharacterNow()
{
    static SpikeCharacter character;
    return character;
}

SpikeWindow& SpikeWindowNow(std::uint8_t layer)
{
    static std::array<SpikeWindow, 256> windows;
    return windows[layer];
}

SpikeWindow*& SpikeRecording()
{
    static SpikeWindow* recording = nullptr;
    return recording;
}

std::string& SpikeFieldNow()
{
    static std::string field;
    return field;
}

std::uint8_t& SpikeLayerNow()
{
    static std::uint8_t layer = 0;
    return layer;
}

SpikePlacement& SpikePlacementNow()
{
    static SpikePlacement placement;
    return placement;
}
} // namespace Client::Ui
