// The GUI's vertex shader: GuiVertexShader of Render/Gl/Shaders.h in HLSL. A GuiVertex's pixel position from the top
// left plus the command's translation goes to clip space with the screen's size, y up as SDL GPU's clip space; the
// color arrives as four floats. A ported 2D blend's command (spriteSpace) has the SpriteBatch's vertex with y negated
// and goes through the sprites' projection, glm's, column-major as GL reads it, as Sprite.vert.hlsl does.
cbuffer GuiVertexUniforms : register(b0, space1)
{
    float2 screen;
    float2 translation;
    float4x4 projection;
    int spriteSpace;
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
    if (spriteSpace != 0)
    {
        output.position = mul(projection, float4(pixel.x, -pixel.y, 0.0, 1.0));
    }
    else
    {
        output.position = float4(pixel.x / screen.x * 2.0 - 1.0, 1.0 - pixel.y / screen.y * 2.0, 0.0, 1.0);
    }
    return output;
}
