#include "Diagnostics/CrashReporter.h"

#include "Core/Ascii.h"

#include <optional>
#include <string>
#include <string_view>

namespace Client::Diagnostics
{
namespace
{
constexpr std::string_view HttpsScheme = "https://";
constexpr std::string_view BugSplatDomain = ".bugsplat.com";
constexpr std::string_view HostEnd = "/?#:";

bool EndsWithIgnoringCase(std::string_view text, std::string_view suffix)
{
    return text.size() >= suffix.size() &&
           Core::EqualsIgnoringAsciiCase(text.substr(text.size() - suffix.size()), suffix);
}
} // namespace

std::optional<std::string> BugSplatDatabaseOf(std::string_view uploadUrl)
{
    if (uploadUrl.size() < HttpsScheme.size() ||
        !Core::EqualsIgnoringAsciiCase(uploadUrl.substr(0, HttpsScheme.size()), HttpsScheme))
    {
        return std::nullopt;
    }
    uploadUrl.remove_prefix(HttpsScheme.size());
    const std::string_view host = uploadUrl.substr(0, uploadUrl.find_first_of(HostEnd));
    if (!EndsWithIgnoringCase(host, BugSplatDomain))
    {
        return std::nullopt;
    }
    const std::string_view database = host.substr(0, host.size() - BugSplatDomain.size());
    if (database.empty() || database.find('.') != std::string_view::npos)
    {
        return std::nullopt;
    }
    return std::string(database);
}
} // namespace Client::Diagnostics
