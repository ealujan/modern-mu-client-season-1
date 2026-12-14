#pragma once

// The camera's glAlphaFunc(GL_GREATER, 0.25) (06 § Cámara): a pixel is drawn only if its alpha is above this. The one
// value the C++ reads (SpriteBatch's alphaTest, GuiDrawList's AlphaReferenceOf). The GL shaders (Gl/Shaders.h) and the
// SDL GPU's (Gpu/Shaders/*.frag.hlsl) write it in their own language: a test holds the GL ones to it.
namespace Client::Render
{
inline constexpr float AlphaTestReference = 0.25f;
} // namespace Client::Render
