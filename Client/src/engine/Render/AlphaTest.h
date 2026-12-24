#pragma once

// The camera's glAlphaFunc(GL_GREATER, 0.25) (06 § Cámara): a pixel is drawn only if its alpha is above this. The one
// value the C++ reads is GuiDrawList's AlphaReferenceOf (SpriteBatch's alphaTest is a bool: the sprite path passes no
// reference). The sprite and model shaders, GL's (Gl/Shaders.h) and the SDL GPU's (Gpu/Shaders/Sprite.frag.hlsl and
// Model.frag.hlsl), write it in their own language: a test holds each to it.
namespace Client::Render
{
inline constexpr float AlphaTestReference = 0.25f;
} // namespace Client::Render
