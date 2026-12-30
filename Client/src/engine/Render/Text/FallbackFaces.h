#pragma once

#include <string>
#include <vector>

// The faces of the letters that the game's font lacks (a Cyrillic name with a Latin font): whole font files, in the
// order they are asked. A bold font asks the bold ones first. The client ships them (App::ReadFallbackFaces).
namespace Client::Render::Text
{
struct FallbackFace
{
    // The file's bytes.
    std::string file;
    bool bold = false;
};

using FallbackFaces = std::vector<FallbackFace>;
} // namespace Client::Render::Text
