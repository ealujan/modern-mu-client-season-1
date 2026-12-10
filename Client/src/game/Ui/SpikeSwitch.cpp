#include "Ui/SpikeSwitch.h"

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
} // namespace Client::Ui
