#include "Cli/Run.h"

#include <CLI/App.hpp>
// CLI11 is header only: CLI::App needs the definitions of its help and config formatters.
#include <CLI/Config.hpp>    // IWYU pragma: keep
#include <CLI/Formatter.hpp> // IWYU pragma: keep

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char* argv[])
{
    CLI::App app;
    char** utf8 = app.ensure_utf8(argv);
    const std::vector<std::string> arguments(utf8 + 1, utf8 + argc);
    return Client::Cli::Run(arguments, std::cin, std::cout, std::cerr);
}
