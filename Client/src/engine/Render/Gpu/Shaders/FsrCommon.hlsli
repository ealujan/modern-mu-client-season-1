// FSR 1's EASU and RCAS, their 32-bit float paths, from AMD's FidelityFX Super Resolution 1.0 (ffx_fsr1.h and the
// helpers of ffx_a.h it uses, v1.20210629, https://github.com/GPUOpen-Effects/FidelityFX-FSR), in plain HLSL. Before
// including it, a shader defines EASU's three gathers (FsrEasuRF, FsrEasuGF, FsrEasuBF) or RCAS's load (FsrRcasLoadF).
//
// Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files(the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and / or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions :
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.

// ffx_a.h's approximations: a reciprocal and a reciprocal square root from the float's bits, and a reciprocal refined
// by one Newton step.
float FsrApproxLowRcp(float a)
{
    return asfloat(0x7ef07ebbu - asuint(a));
}

float FsrApproxLowRsq(float a)
{
    return asfloat(0x5f347d74u - (asuint(a) >> 1u));
}

float FsrApproxMediumRcp(float a)
{
    float b = asfloat(0x7ef19fffu - asuint(a));
    return b * (-b * a + 2.0);
}

float FsrMax3(float x, float y, float z)
{
    return max(x, max(y, z));
}

float FsrMin3(float x, float y, float z)
{
    return min(x, min(y, z));
}

#ifndef FSR_RCAS_ONLY

// One tap of EASU's kernel: a windowed approximation of Lanczos 2 along the edge's direction and length.
void FsrEasuTapF(inout float3 aC, inout float aW, float2 off, float2 dir, float2 len, float lob, float clp, float3 c)
{
    float2 v;
    v.x = (off.x * (dir.x)) + (off.y * dir.y);
    v.y = (off.x * (-dir.y)) + (off.y * dir.x);
    v *= len;
    float d2 = v.x * v.x + v.y * v.y;
    d2 = min(d2, clp);
    float wB = (2.0 / 5.0) * d2 + (-1.0);
    float wA = lob * d2 + (-1.0);
    wB *= wB;
    wA *= wA;
    wB = (25.0 / 16.0) * wB + (-(25.0 / 16.0 - 1.0));
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

// The direction and length of the edge around one of the four nearest texels, weighted bilinearly.
void FsrEasuSetF(inout float2 dir, inout float len, float2 pp, bool biS, bool biT, bool biU, bool biV, float lA,
                 float lB, float lC, float lD, float lE)
{
    float w = 0.0;
    if (biS)
        w = (1.0 - pp.x) * (1.0 - pp.y);
    if (biT)
        w = pp.x * (1.0 - pp.y);
    if (biU)
        w = (1.0 - pp.x) * pp.y;
    if (biV)
        w = pp.x * pp.y;
    float dc = lD - lC;
    float cb = lC - lB;
    float lenX = max(abs(dc), abs(cb));
    lenX = FsrApproxLowRcp(lenX);
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = saturate(abs(dirX) * lenX);
    lenX *= lenX;
    len += lenX * w;
    float ec = lE - lC;
    float ca = lC - lA;
    float lenY = max(abs(ec), abs(ca));
    lenY = FsrApproxLowRcp(lenY);
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = saturate(abs(dirY) * lenY);
    lenY *= lenY;
    len += lenY * w;
}

// EASU for the output pixel ip: 12 taps around it, shaped by the local edge, clamped to the 4 nearest texels' range.
void FsrEasuF(out float3 pix, uint2 ip, uint4 con0, uint4 con1, uint4 con2, uint4 con3)
{
    float2 pp = float2(ip) * asfloat(con0.xy) + asfloat(con0.zw);
    float2 fp = floor(pp);
    pp -= fp;
    float2 p0 = fp * asfloat(con1.xy) + asfloat(con1.zw);
    float2 p1 = p0 + asfloat(con2.xy);
    float2 p2 = p0 + asfloat(con2.zw);
    float2 p3 = p0 + asfloat(con3.xy);
    float4 bczzR = FsrEasuRF(p0);
    float4 bczzG = FsrEasuGF(p0);
    float4 bczzB = FsrEasuBF(p0);
    float4 ijfeR = FsrEasuRF(p1);
    float4 ijfeG = FsrEasuGF(p1);
    float4 ijfeB = FsrEasuBF(p1);
    float4 klhgR = FsrEasuRF(p2);
    float4 klhgG = FsrEasuGF(p2);
    float4 klhgB = FsrEasuBF(p2);
    float4 zzonR = FsrEasuRF(p3);
    float4 zzonG = FsrEasuGF(p3);
    float4 zzonB = FsrEasuBF(p3);
    float4 bczzL = bczzB * 0.5 + (bczzR * 0.5 + bczzG);
    float4 ijfeL = ijfeB * 0.5 + (ijfeR * 0.5 + ijfeG);
    float4 klhgL = klhgB * 0.5 + (klhgR * 0.5 + klhgG);
    float4 zzonL = zzonB * 0.5 + (zzonR * 0.5 + zzonG);
    float bL = bczzL.x;
    float cL = bczzL.y;
    float iL = ijfeL.x;
    float jL = ijfeL.y;
    float fL = ijfeL.z;
    float eL = ijfeL.w;
    float kL = klhgL.x;
    float lL = klhgL.y;
    float hL = klhgL.z;
    float gL = klhgL.w;
    float oL = zzonL.z;
    float nL = zzonL.w;
    float2 dir = float2(0.0, 0.0);
    float len = 0.0;
    FsrEasuSetF(dir, len, pp, true, false, false, false, bL, eL, fL, gL, jL);
    FsrEasuSetF(dir, len, pp, false, true, false, false, cL, fL, gL, hL, kL);
    FsrEasuSetF(dir, len, pp, false, false, true, false, fL, iL, jL, kL, nL);
    FsrEasuSetF(dir, len, pp, false, false, false, true, gL, jL, kL, lL, oL);
    float2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = FsrApproxLowRsq(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= float2(dirR, dirR);
    len = len * 0.5;
    len *= len;
    float stretch = (dir.x * dir.x + dir.y * dir.y) * FsrApproxLowRcp(max(abs(dir.x), abs(dir.y)));
    float2 len2 = float2(1.0 + (stretch - 1.0) * len, 1.0 + (-0.5) * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = FsrApproxLowRcp(lob);
    float3 f = float3(ijfeR.z, ijfeG.z, ijfeB.z);
    float3 g = float3(klhgR.w, klhgG.w, klhgB.w);
    float3 j = float3(ijfeR.y, ijfeG.y, ijfeB.y);
    float3 k = float3(klhgR.x, klhgG.x, klhgB.x);
    float3 min4 = min(min(f, min(g, j)), k);
    float3 max4 = max(max(f, max(g, j)), k);
    float3 aC = float3(0.0, 0.0, 0.0);
    float aW = 0.0;
    FsrEasuTapF(aC, aW, float2(0.0, -1.0) - pp, dir, len2, lob, clp, float3(bczzR.x, bczzG.x, bczzB.x));
    FsrEasuTapF(aC, aW, float2(1.0, -1.0) - pp, dir, len2, lob, clp, float3(bczzR.y, bczzG.y, bczzB.y));
    FsrEasuTapF(aC, aW, float2(-1.0, 1.0) - pp, dir, len2, lob, clp, float3(ijfeR.x, ijfeG.x, ijfeB.x));
    FsrEasuTapF(aC, aW, float2(0.0, 1.0) - pp, dir, len2, lob, clp, j);
    FsrEasuTapF(aC, aW, float2(0.0, 0.0) - pp, dir, len2, lob, clp, f);
    FsrEasuTapF(aC, aW, float2(-1.0, 0.0) - pp, dir, len2, lob, clp, float3(ijfeR.w, ijfeG.w, ijfeB.w));
    FsrEasuTapF(aC, aW, float2(1.0, 1.0) - pp, dir, len2, lob, clp, k);
    FsrEasuTapF(aC, aW, float2(2.0, 1.0) - pp, dir, len2, lob, clp, float3(klhgR.y, klhgG.y, klhgB.y));
    FsrEasuTapF(aC, aW, float2(2.0, 0.0) - pp, dir, len2, lob, clp, float3(klhgR.z, klhgG.z, klhgB.z));
    FsrEasuTapF(aC, aW, float2(1.0, 0.0) - pp, dir, len2, lob, clp, g);
    FsrEasuTapF(aC, aW, float2(1.0, 2.0) - pp, dir, len2, lob, clp, float3(zzonR.z, zzonG.z, zzonB.z));
    FsrEasuTapF(aC, aW, float2(0.0, 2.0) - pp, dir, len2, lob, clp, float3(zzonR.w, zzonG.w, zzonB.w));
    pix = min(max4, max(min4, aC * (1.0 / aW)));
}

#else

// The strongest sharpening RCAS gives before its results look unnatural.
static const float FsrRcasLimit = 0.25 - (1.0 / 16.0);

// RCAS for the pixel ip: a cross of 5 taps whose negative lobe is as strong as it can be without clipping, times the
// sharpness of con.x (exp2(-stops)).
void FsrRcasF(out float pixR, out float pixG, out float pixB, uint2 ip, uint4 con)
{
    int2 sp = int2(ip);
    float3 b = FsrRcasLoadF(sp + int2(0, -1)).rgb;
    float3 d = FsrRcasLoadF(sp + int2(-1, 0)).rgb;
    float3 e = FsrRcasLoadF(sp).rgb;
    float3 f = FsrRcasLoadF(sp + int2(1, 0)).rgb;
    float3 h = FsrRcasLoadF(sp + int2(0, 1)).rgb;
    float mn4R = min(FsrMin3(b.r, d.r, f.r), h.r);
    float mn4G = min(FsrMin3(b.g, d.g, f.g), h.g);
    float mn4B = min(FsrMin3(b.b, d.b, f.b), h.b);
    float mx4R = max(FsrMax3(b.r, d.r, f.r), h.r);
    float mx4G = max(FsrMax3(b.g, d.g, f.g), h.g);
    float mx4B = max(FsrMax3(b.b, d.b, f.b), h.b);
    float2 peakC = float2(1.0, -1.0 * 4.0);
    float hitMinR = min(mn4R, e.r) * (1.0 / (4.0 * mx4R));
    float hitMinG = min(mn4G, e.g) * (1.0 / (4.0 * mx4G));
    float hitMinB = min(mn4B, e.b) * (1.0 / (4.0 * mx4B));
    float hitMaxR = (peakC.x - max(mx4R, e.r)) * (1.0 / (4.0 * mn4R + peakC.y));
    float hitMaxG = (peakC.x - max(mx4G, e.g)) * (1.0 / (4.0 * mn4G + peakC.y));
    float hitMaxB = (peakC.x - max(mx4B, e.b)) * (1.0 / (4.0 * mn4B + peakC.y));
    float lobeR = max(-hitMinR, hitMaxR);
    float lobeG = max(-hitMinG, hitMaxG);
    float lobeB = max(-hitMinB, hitMaxB);
    float lobe = max(-FsrRcasLimit, min(FsrMax3(lobeR, lobeG, lobeB), 0.0)) * asfloat(con.x);
    float rcpL = FsrApproxMediumRcp(4.0 * lobe + 1.0);
    pixR = (lobe * b.r + lobe * d.r + lobe * h.r + lobe * f.r + e.r) * rcpL;
    pixG = (lobe * b.g + lobe * d.g + lobe * h.g + lobe * f.g + e.g) * rcpL;
    pixB = (lobe * b.b + lobe * d.b + lobe * h.b + lobe * f.b + e.b) * rcpL;
}

#endif
