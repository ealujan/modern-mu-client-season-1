#pragma once

#include <istream>
#include <ostream>
#include <span>
#include <string>

// muworld: one JSON line on `out`, or on `err` when the command fails (the ai-native-cli skill's envelope).
namespace Client::Cli
{
// `arguments` in UTF-8, without the program's name. Returns the exit code.
int Run(std::span<const std::string> arguments, std::istream& in, std::ostream& out, std::ostream& err);
} // namespace Client::Cli
