#pragma once

namespace Client::Kernel
{
// MuRet's (ADR 0030): a light the original draws again in each 40 ms step (a fire's, a lamp's, a character's), as it
// shows at 60: from what it showed on the last mark to the intensity drawn there.
struct LightFlicker
{
    float from = 0.0f;
    float to = 0.0f;
    float shown = 0.0f;
    bool lit = false;
};
} // namespace Client::Kernel
