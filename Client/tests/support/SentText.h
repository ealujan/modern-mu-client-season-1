#pragma once

#include "Network/WireText.h"

#include <string>
#include <string_view>

// What a writer is given for a text's bytes. The writers' goldens (protocol/test_wire_goldens.cpp) go through here, so
// that they stay as written whatever type the writers take.
namespace Client::Tests
{
inline Network::WireText Sent(std::string_view bytes)
{
    return Network::WireText(std::string(bytes));
}
} // namespace Client::Tests
