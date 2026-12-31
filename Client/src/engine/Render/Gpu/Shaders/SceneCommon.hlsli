// What the scene's effects share: GpuSceneEffects.cpp's SceneUniforms, byte for byte, and the places they give.
struct SceneCamera
{
    // The eye, and the way to the picture's top left corner, to its right and down, all at an eye depth of 1.
    float3 eye;
    float depthScale;
    float3 corner;
    float depthOffset;
    float3 right;
    float unused0;
    float3 down;
    float unused1;
    // The picture's rectangle, in pixels of the target.
    float2 origin;
    float2 size;
};

// The eye's distance of a depth texture's value.
float EyeDistance(SceneCamera camera, float depth)
{
    return camera.depthOffset / (depth * 2.0f - 1.0f + camera.depthScale);
}

float3 WayTo(SceneCamera camera, float2 pixel)
{
    const float2 at = (pixel - camera.origin) / camera.size;
    return camera.corner + camera.right * at.x + camera.down * at.y;
}

float3 PlaceOf(SceneCamera camera, float2 pixel, float depth)
{
    return camera.eye + WayTo(camera, pixel) * EyeDistance(camera, depth);
}

// Jimenez's interleaved gradient noise, from 0 to 1.
float GradientNoise(float2 pixel)
{
    return frac(52.9829189f * frac(dot(pixel, float2(0.06711056f, 0.00583715f))));
}

static const float Turn = 6.2831853f;
static const float GoldenAngle = 2.3999632f;

// Point `index` of `count` spread evenly over a disk of radius 1.
float2 DiskPoint(int index, int count, float turn)
{
    const float angle = index * GoldenAngle + turn * Turn;
    return sqrt((index + 0.5f) / count) * float2(cos(angle), sin(angle));
}
