#pragma once

#include "EngineApi.h"
#include "Render/SpriteBatch.h"
#include "Render/TextureSlot.h"

// 0x6218f0's digits (06 § HUD y ventanas): Interface\FontTest.tga's atlas, 16 columns of 16 pixels in a 32-pixel row of
// the 64 in height, in `digits`.
namespace Client::Render
{
// 0x6218f0(x, y, n, w, h): `number` in decimal (_itoa base 10) centered on `x`: shifts the x by half the digits' width
// (len · w · 0.5) and draws each character c with 0x621b60(digits, x, y, w, h, (c − '0') · 0.0625, 0, 0.0625, 0.5, 1,
// 1, 0), scaled and without alpha, with whatever color and blend are set; after each one it adds w · 0.7 as float. A
// negative's '-' is the digit −3, as in the original. Returns the final x.
ENGINE_API float DrawDigits(SpriteBatch& sprites, TextureSlot digits, float x, float y, int number, float width,
                            float height);
} // namespace Client::Render
