#include "Kernel/WorldTextQueue.h"
#include "Core/CStrings.h"
#include "Core/Letters.h"

#include <glm/ext/vector_float3.hpp>

#include <string>
#include <string_view>

namespace Client::Kernel
{
void QueueWorldText(WorldTextQueue& queue, std::string_view text, const glm::vec3& position)
{
    text = Core::FirstLetters(Core::UpToNul(text), WorldTextSize);
    queue.push_back(WorldText{.text = std::string(text), .position = position});
}
} // namespace Client::Kernel
