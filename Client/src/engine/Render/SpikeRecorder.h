#pragma once

#include "Render/Text/TextBox.h"
#include "Render/Text/TextStyle.h"

#include <cstdint>
#include <string_view>

// Spike (never merged): the front end's RmlUi copy. Its windows draw with SpriteBatch::Image and Quad and a
// Frame::ITextDrawer, without the game's recording primitives, so the batch hands those calls to a recorder while one
// is set (SpriteBatch::SpikeRecordInto): what the recorder takes is not drawn.
namespace Client::Render
{
class SpriteBatch;
struct OriginalQuad;
struct UiImage;

// Which Frame::ITextDrawer call a text came from, with its arguments as Frame::TextCacheDrawer received them.
enum class SpikeTextCall : std::uint8_t
{
    Draw,
    ClippedAtLeft,
    Columns,
    ColumnsAtPixels,
    Boxed,
};

struct SpikeTextDraw
{
    SpikeTextCall call = SpikeTextCall::Draw;
    int x = 0;
    int y = 0;
    std::string_view text;
    Text::TextStyle style;
    int firstColumn = 0;
    int columns = 0;
    Text::BoxShape box{};
    bool clampY = false;
};

class ISpikeRecorder
{
public:
    ISpikeRecorder() = default;
    ISpikeRecorder(const ISpikeRecorder&) = delete;
    ISpikeRecorder& operator=(const ISpikeRecorder&) = delete;
    ISpikeRecorder(ISpikeRecorder&&) = delete;
    ISpikeRecorder& operator=(ISpikeRecorder&&) = delete;
    virtual ~ISpikeRecorder() = default;

    // Each answers whether it took the call; the batch's state changes as if it had been drawn.
    [[nodiscard]] virtual bool Quad(SpriteBatch& batch, const OriginalQuad& quad) = 0;
    [[nodiscard]] virtual bool Image(SpriteBatch& batch, const UiImage& image) = 0;
    [[nodiscard]] virtual bool Text(SpriteBatch& batch, const SpikeTextDraw& text) = 0;
};
} // namespace Client::Render
