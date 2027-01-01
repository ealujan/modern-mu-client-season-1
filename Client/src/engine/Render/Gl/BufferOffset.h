#pragma once

#include <cstddef>

namespace Client::Render::Gl
{
// An offset inside the bound buffer, where OpenGL's calls ask for a pointer.
[[nodiscard]] inline const void* BufferOffset(std::size_t bytes)
{
    return reinterpret_cast<const void*>(bytes);
}
} // namespace Client::Render::Gl
