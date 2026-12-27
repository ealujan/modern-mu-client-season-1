#pragma once

#include <optional>
#include <string_view>

// The `shape="ui-image ..."` of <mu-img> (Render::UiImage): either the nine numbers of the first spike, or keywords.
namespace Client::Gui
{
// What a ui-image shape gives besides its place and size. The nine numbers also give the texture's sides and a frame.
struct UiImageShape
{
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    bool resizedWidth = false;
    bool resizedHeight = false;
    // 0x647260's frame, from the nine-number form: its top row, its left column.
    std::optional<int> frameTop;
    int frameLeft = 0;
    std::optional<int> uvHeight;
    // The texture's sides the nine-number form states; the keywords take the art's buffer.
    std::optional<float> textureWidth;
    std::optional<float> textureHeight;
    // The whole screen of the canvas (a full-screen window's darkening), whatever the element's place and size.
    bool screen = false;
};

// `text` after "ui-image": nothing, the nine numbers (fx fy tw th resizedWidth resizedHeight frameTop frameLeft
// uvHeight, -1 for no frame or no uv height), or the keywords `scale <fx> <fy>`, `resized-width`, `resized-height`,
// `uv-height <h>`, `frame <left> <top>` and `screen`, each once. None for anything else.
[[nodiscard]] std::optional<UiImageShape> ParseUiImageShape(std::string_view text);
} // namespace Client::Gui
