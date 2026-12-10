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
} // namespace Client::Ui
