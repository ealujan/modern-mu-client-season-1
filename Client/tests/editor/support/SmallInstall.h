#pragma once

#include "Document/DocumentState.h"
#include "Document/LoadDocument.h"

// A one-world install that every check test breaks in one place: World 1 alone, flat heights of 100, tiles and alpha
// 0, attributes 0 but Q-C26's cell (135, 123) at 5 on both sides, models 0 to 9, two objects, a spawn in each
// arrangement, two gates on both sides and four monster types.
namespace Client::Tests
{
[[nodiscard]] Document::InstallBytes SmallInstallBytes();
[[nodiscard]] Document::DocumentState SmallInstall();
} // namespace Client::Tests
