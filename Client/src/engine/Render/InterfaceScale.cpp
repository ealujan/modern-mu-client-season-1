#include "Render/InterfaceScale.h"

#include <algorithm>
#include <atomic>

namespace Client::Render
{
namespace
{
std::atomic<int> s_percent = DefaultInterfaceScalePercent;
} // namespace

bool IsValidInterfaceScale(int percent)
{
    return percent >= MinInterfaceScalePercent && percent <= MaxInterfaceScalePercent;
}

void SetInterfaceScalePercent(int percent)
{
    s_percent = std::clamp(percent, MinInterfaceScalePercent, MaxInterfaceScalePercent);
}

int InterfaceScalePercent()
{
    return s_percent;
}
} // namespace Client::Render
