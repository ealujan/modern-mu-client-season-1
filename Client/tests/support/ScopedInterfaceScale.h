#pragma once

#include "Render/InterfaceScale.h"

// Sets the interface's scale for a test and gives the previous one back, so no other test of the binary sees it.
namespace Client::Tests
{
class ScopedInterfaceScale
{
public:
    explicit ScopedInterfaceScale(int percent) : m_previous(Render::InterfaceScalePercent())
    {
        Render::SetInterfaceScalePercent(percent);
    }
    ~ScopedInterfaceScale()
    {
        Render::SetInterfaceScalePercent(m_previous);
    }
    ScopedInterfaceScale(const ScopedInterfaceScale&) = delete;
    ScopedInterfaceScale& operator=(const ScopedInterfaceScale&) = delete;
    ScopedInterfaceScale(ScopedInterfaceScale&&) = delete;
    ScopedInterfaceScale& operator=(ScopedInterfaceScale&&) = delete;

private:
    int m_previous;
};
} // namespace Client::Tests
