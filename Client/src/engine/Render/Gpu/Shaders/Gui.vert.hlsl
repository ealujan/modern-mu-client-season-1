// The GUI's vertex shader: GuiVertexShader of Render/Gl/Shaders.h in HLSL. A GuiVertex's pixel position from the top
// left plus the command's translation goes to clip space with the screen's size, y up as SDL GPU's clip space; the
// color arrives as four normalized bytes, r first.
cbuffer GuiVertexUniforms : register(b0, space1)
{
    float2 screen;
    float2 translation;
};

struct Input
{
    [[vk::location(0)]] float2 position : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    [[vk::location(2)]] float2 uv : TEXCOORD2;
};

struct Output
{
    [[vk::location(0)]] float2 uv : TEXCOORD0;
    [[vk::location(1)]] float4 color : TEXCOORD1;
    float4 position : SV_Position;
};

Output main(Input input)
{
    Output output;
    float2 pixel = input.position + translation;
    output.uv = input.uv;
    output.color = input.color;
    output.position = float4(pixel.x / screen.x * 2.0 - 1.0, 1.0 - pixel.y / screen.y * 2.0, 0.0, 1.0);
    return output;
}
