#include "Ui/SpikeSwitch.h"

namespace Client::Ui
{
SpikeSeen& SpikeSeenNow()
{
    static SpikeSeen seen;
    return seen;
}
} // namespace Client::Ui
