// puerta.cpp: draws a scene of puerta.py from the front with traced light: puerta <scene> <picture> <width> <height>
// <samples>. The picture is raw floats, four a pixel: the light, not yet graded, and how much of the pixel is not sky.
// The sun is high on the left, on the viewer's side, and what it does not reach has the sky's dim light, the fires' and
// what the stone gives back.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numeric>
#include <thread>
#include <vector>

namespace
{
constexpr int Workers = 2;
constexpr float Farthest = 1e9F;
constexpr float Pi = 3.14159265F;

struct Vector
{
    float x = 0, y = 0, z = 0;
    float operator[](int axis) const
    {
        return axis == 0 ? x : axis == 1 ? y : z;
    }
};
Vector operator+(Vector a, Vector b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vector operator-(Vector a, Vector b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vector operator*(Vector a, Vector b)
{
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}
Vector operator*(Vector a, float by)
{
    return {a.x * by, a.y * by, a.z * by};
}
float Dot(Vector a, Vector b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vector Cross(Vector a, Vector b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Length(Vector a)
{
    return std::sqrt(Dot(a, a));
}
Vector Unit(Vector a)
{
    return a * (1 / std::max(Length(a), 1e-12F));
}
Vector Least(Vector a, Vector b)
{
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
}
Vector Most(Vector a, Vector b)
{
    return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
}

// A picture's sizes, each half the one before, in bytes as the file has them.
struct Level
{
    int width = 0, height = 0;
    std::vector<std::uint8_t> texels;
};
struct Texture
{
    std::vector<Level> levels;
    float relief = 0, shine = 0;
    bool holes = false;
};

struct Corner
{
    Vector at, normal;
    float u, v;
};
struct Triangle
{
    float texture;
    Corner corners[3];
};
static_assert(sizeof(Triangle) == 25 * sizeof(float));

// Where the picture is in the world: a frame that faces the viewer at `depth`, and the eye.
struct Camera
{
    Vector eye;
    float left, right, bottom, top, depth;
};

struct Scene
{
    Camera camera{};
    std::vector<Texture> textures;
    std::vector<Triangle> triangles;
};

template <typename T> void Read(std::FILE* file, T* into, std::size_t count)
{
    if (std::fread(into, sizeof(T), count, file) != count)
    {
        std::fputs("the scene ends too early\n", stderr);
        std::exit(1);
    }
}

Level Halved(const Level& from)
{
    Level half{std::max(1, from.width / 2), std::max(1, from.height / 2), {}};
    half.texels.resize(std::size_t(half.width) * half.height * 4);
    for (int y = 0; y < half.height; ++y)
        for (int x = 0; x < half.width; ++x)
            for (int c = 0; c < 4; ++c)
            {
                int sum = 2;
                for (int corner = 0; corner < 4; ++corner)
                {
                    const int fromX = std::min(x * 2 + corner % 2, from.width - 1);
                    const int fromY = std::min(y * 2 + corner / 2, from.height - 1);
                    sum += from.texels[(std::size_t(fromY) * from.width + fromX) * 4 + c];
                }
                half.texels[(std::size_t(y) * half.width + x) * 4 + c] = std::uint8_t(sum / 4);
            }
    return half;
}

Scene ReadScene(const char* path)
{
    std::FILE* file = std::fopen(path, "rb");
    if (file == nullptr)
        std::exit(1);
    Scene scene;
    std::array<std::int32_t, 2> counts{};
    Read(file, counts.data(), 2);
    Read(file, &scene.camera, 1);
    scene.textures.resize(counts[0]);
    for (Texture& texture : scene.textures)
    {
        std::array<std::int32_t, 2> size{};
        Read(file, size.data(), 2);
        Read(file, &texture.relief, 1);
        Read(file, &texture.shine, 1);
        Level level{size[0], size[1], std::vector<std::uint8_t>(std::size_t(size[0]) * size[1] * 4)};
        Read(file, level.texels.data(), level.texels.size());
        for (std::size_t alpha = 3; alpha < level.texels.size() && !texture.holes; alpha += 4)
            texture.holes = level.texels[alpha] < 128;
        texture.levels.push_back(std::move(level));
        while (texture.levels.back().width > 1 || texture.levels.back().height > 1)
            texture.levels.push_back(Halved(texture.levels.back()));
    }
    scene.triangles.resize(counts[1]);
    Read(file, scene.triangles.data(), scene.triangles.size());
    std::fclose(file);
    return scene;
}

using Color = std::array<float, 4>;

Color Bilinear(const Level& level, float u, float v)
{
    u = (u - std::floor(u)) * level.width - 0.5F;
    v = (v - std::floor(v)) * level.height - 0.5F;
    const int left = int(std::floor(u)), top = int(std::floor(v));
    const float alongX = u - left, alongY = v - top;
    Color color{};
    for (int corner = 0; corner < 4; ++corner)
    {
        const int x = (left + corner % 2 + level.width) % level.width;
        const int y = (top + corner / 2 + level.height) % level.height;
        const float share = (corner % 2 ? alongX : 1 - alongX) * (corner / 2 ? alongY : 1 - alongY) / 255.0F;
        for (int c = 0; c < 4; ++c)
            color[c] += share * level.texels[(std::size_t(y) * level.width + x) * 4 + c];
    }
    return color;
}

Color Sample(const Texture& texture, float u, float v, float level)
{
    level = std::clamp(level, 0.0F, float(texture.levels.size()) - 1);
    const auto whole = std::size_t(level);
    Color color = Bilinear(texture.levels[whole], u, v);
    const float rest = level - whole;
    if (rest > 0.01F && whole + 1 < texture.levels.size())
    {
        const Color next = Bilinear(texture.levels[whole + 1], u, v);
        for (int c = 0; c < 4; ++c)
            color[c] += (next[c] - color[c]) * rest;
    }
    return color;
}

float Gray(const Color& color)
{
    return 0.3F * color[0] + 0.59F * color[1] + 0.11F * color[2];
}

struct Ray
{
    Vector from, to;
};
struct Hit
{
    float far = Farthest, toB = 0, toC = 0;
    int triangle = -1;
};

// The scene's triangles in a tree of boxes.
class Tree
{
public:
    explicit Tree(const Scene& scene) : m_scene(scene), m_order(scene.triangles.size())
    {
        std::iota(m_order.begin(), m_order.end(), 0);
        for (const Triangle& triangle : scene.triangles)
        {
            const Vector a = triangle.corners[0].at, b = triangle.corners[1].at, c = triangle.corners[2].at;
            m_low.push_back(Least(a, Least(b, c)));
            m_high.push_back(Most(a, Most(b, c)));
        }
        m_boxes.reserve(m_order.size() * 2);
        m_boxes.emplace_back();
        Split(0, 0, int(m_order.size()));
    }

    // The nearest thing the ray meets before `limit`; with `any`, the first one that is found.
    [[nodiscard]] Hit Meet(const Ray& ray, float limit, bool any) const
    {
        Hit hit;
        hit.far = limit;
        const Vector over{1 / ray.to.x, 1 / ray.to.y, 1 / ray.to.z};
        std::array<int, 64> left{};
        int waiting = 1;
        while (waiting > 0)
        {
            const Box& box = m_boxes[left[--waiting]];
            if (Enters(box, ray.from, over) >= hit.far)
                continue;
            if (box.count > 0)
            {
                for (int index = box.first; index < box.first + box.count; ++index)
                    if (Meets(ray, m_order[index], hit) && any)
                        return hit;
                continue;
            }
            const bool secondFirst =
                Enters(m_boxes[box.first + 1], ray.from, over) < Enters(m_boxes[box.first], ray.from, over);
            left[waiting++] = box.first + (secondFirst ? 0 : 1);
            left[waiting++] = box.first + (secondFirst ? 1 : 0);
        }
        return hit;
    }

private:
    // With a count, some triangles of the order; without it, the two boxes from `first` on.
    struct Box
    {
        Vector low, high;
        int first = 0, count = 0;
    };

    static float Enters(const Box& box, Vector from, Vector over)
    {
        const Vector one = (box.low - from) * over, other = (box.high - from) * over;
        const Vector in = Least(one, other), out = Most(one, other);
        const float enters = std::max({in.x, in.y, in.z, 0.0F}), leaves = std::min({out.x, out.y, out.z});
        return enters <= leaves ? enters : Farthest;
    }

    bool Meets(const Ray& ray, int index, Hit& hit) const
    {
        const Triangle& triangle = m_scene.triangles[index];
        const Corner &a = triangle.corners[0], &b = triangle.corners[1], &c = triangle.corners[2];
        const Vector alongB = b.at - a.at, alongC = c.at - a.at, across = Cross(ray.to, alongC);
        const float area = Dot(alongB, across);
        if (std::abs(area) < 1e-9F)
            return false;
        const Vector from = ray.from - a.at, turned = Cross(from, alongB);
        const float toB = Dot(from, across) / area, toC = Dot(ray.to, turned) / area, far = Dot(alongC, turned) / area;
        if (toB < 0 || toC < 0 || toB + toC > 1 || far <= 1e-3F || far >= hit.far)
            return false;
        const Texture& texture = m_scene.textures[int(triangle.texture)];
        const float toA = 1 - toB - toC;
        if (texture.holes &&
            Sample(texture, a.u * toA + b.u * toB + c.u * toC, a.v * toA + b.v * toB + c.v * toC, 0)[3] < 0.4F)
            return false;
        hit = {far, toB, toC, index};
        return true;
    }

    void Split(int box, int first, int last)
    {
        Vector low{Farthest, Farthest, Farthest}, high = low * -1.0F, lowest = low, highest = high;
        for (int index = first; index < last; ++index)
        {
            const int triangle = m_order[index];
            low = Least(low, m_low[triangle]), high = Most(high, m_high[triangle]);
            const Vector middle = m_low[triangle] + m_high[triangle];
            lowest = Least(lowest, middle), highest = Most(highest, middle);
        }
        m_boxes[box].low = low, m_boxes[box].high = high;
        constexpr int Few = 3, Bins = 16;
        const auto side = [](Vector from, Vector to) {
            return (to.x - from.x) * (to.y - from.y) + (to.y - from.y) * (to.z - from.z) +
                   (to.z - from.z) * (to.x - from.x);
        };
        float best = side(low, high) * float(last - first);
        int bestAxis = -1, bestBin = 0;
        const auto binOf = [&](int triangle, int axis)
        {
            const float middle = (m_low[triangle] + m_high[triangle])[axis];
            return std::min(Bins - 1, int((middle - lowest[axis]) / (highest[axis] - lowest[axis]) * Bins));
        };
        for (int axis = 0; axis < 3 && last - first > Few; ++axis)
        {
            if (highest[axis] - lowest[axis] < 1e-3F)
                continue;
            struct Bin
            {
                Vector low{Farthest, Farthest, Farthest}, high{-Farthest, -Farthest, -Farthest};
                int count = 0;
                void Add(Vector otherLow, Vector otherHigh, int more)
                {
                    low = Least(low, otherLow), high = Most(high, otherHigh), count += more;
                }
            };
            std::array<Bin, Bins> bins{}, after{};
            for (int index = first; index < last; ++index)
                bins[binOf(m_order[index], axis)].Add(m_low[m_order[index]], m_high[m_order[index]], 1);
            Bin sum;
            for (int bin = Bins - 1; bin > 0; --bin)
                sum.Add(bins[bin].low, bins[bin].high, bins[bin].count), after[bin] = sum;
            sum = {};
            for (int bin = 1; bin < Bins; ++bin)
            {
                sum.Add(bins[bin - 1].low, bins[bin - 1].high, bins[bin - 1].count);
                if (sum.count == 0 || after[bin].count == 0)
                    continue;
                const float cost = side(sum.low, sum.high) * float(sum.count) +
                                   side(after[bin].low, after[bin].high) * float(after[bin].count);
                if (cost < best)
                    best = cost, bestAxis = axis, bestBin = bin;
            }
        }
        if (bestAxis < 0)
        {
            m_boxes[box].first = first, m_boxes[box].count = last - first;
            return;
        }
        const auto middle = std::partition(m_order.begin() + first, m_order.begin() + last,
                                           [&](int triangle) { return binOf(triangle, bestAxis) < bestBin; });
        const int half = int(middle - m_order.begin()), children = int(m_boxes.size());
        m_boxes.emplace_back(), m_boxes.emplace_back();
        m_boxes[box].first = children;
        Split(children, first, half);
        Split(children + 1, half, last);
    }

    const Scene& m_scene;
    std::vector<int> m_order;
    std::vector<Vector> m_low, m_high;
    std::vector<Box> m_boxes;
};

// Numbers from 0 to 1 that fill it evenly from one sample to the next, and differ from pixel to pixel.
class Chance
{
public:
    Chance(std::uint32_t pixel, int sample) : m_state(pixel * 747796405U + 2891336453U), m_sample(sample) {}
    float Next()
    {
        m_state = m_state * 1664525U + 1013904223U;
        const std::uint32_t mixed = ((m_state >> 16U) ^ m_state) * 73244475U;
        const double start = double((mixed >> 16U) ^ mixed) / 4294967296.0;
        // One for each number that a sample can ask for.
        constexpr std::array<double, 23> Steps{0.7548776662, 0.5698402910, 0.4142135624, 0.7320508076, 0.2360679775,
                                               0.6457513111, 0.3166247904, 0.6055512755, 0.1231056256, 0.3588989435,
                                               0.7958315233, 0.3851648071, 0.5677643628, 0.0827625303, 0.4031242374,
                                               0.5574385243, 0.8556546004, 0.2801098893, 0.6811457479, 0.8102496759,
                                               0.1853527719, 0.4261497732, 0.5440037453};
        const double value = start + m_sample * Steps[m_drawn++ % Steps.size()];
        return std::min(float(value - std::floor(value)), 0.999999F);
    }

private:
    std::uint32_t m_state;
    int m_sample, m_drawn = 0;
};

// A lamp of the scene: where it is, its size and its light.
struct Lamp
{
    Vector at;
    float size;
    Vector light;
};

class View
{
public:
    View(const Scene& scene, int width, int height, int samples)
        : m_scene(scene), m_tree(scene), m_width(width), m_height(height), m_samples(samples),
          m_picture(std::size_t(width) * height * 4)
    {
    }

    const std::vector<float>& Draw()
    {
        std::atomic<int> next = 0;
        {
            std::vector<std::jthread> workers;
            for (int worker = 0; worker < Workers; ++worker)
                workers.emplace_back(
                    [this, &next]
                    {
                        for (int row = next++; row < m_height; row = next++)
                            for (int column = 0; column < m_width; ++column)
                                DrawPixel(column, row);
                    });
        }
        return m_picture;
    }

private:
    // What is known of the place a ray meets.
    struct Surface
    {
        Vector at, flat, normal, color;
        float shine;
    };

    void DrawPixel(int column, int row)
    {
        const Camera& camera = m_scene.camera;
        const std::size_t pixel = std::size_t(row) * m_width + column;
        Vector sum;
        float covered = 0;
        for (int sample = 0; sample < m_samples; ++sample)
        {
            Chance chance(std::uint32_t(pixel), sample);
            // Two numbers give a sample that weighs less the farther it is from the pixel's middle, up to a pixel away.
            const auto tent = [](float value)
            { return value < 0.5F ? std::sqrt(2 * value) - 1 : 1 - std::sqrt(2 - 2 * value); };
            const float x = (column + 0.5F + 0.8F * tent(chance.Next())) / m_width;
            const float y = (row + 0.5F + 0.8F * tent(chance.Next())) / m_height;
            const Vector through{camera.left + (camera.right - camera.left) * x, camera.depth,
                                 camera.top + (camera.bottom - camera.top) * y};
            const Ray ray{camera.eye, Unit(through - camera.eye)};
            float far = Farthest;
            Vector light = LightAlong(ray, chance, far);
            // A spark that few samples find would stay as a white dot.
            const float most = std::max({light.x, light.y, light.z, 1e-6F});
            constexpr float Brightest = 3.0F;
            sum = sum + light * std::min(1.0F, Brightest / most);
            covered += far < Farthest ? 1.0F / m_samples : 0.0F;
        }
        const Vector mean = sum * (1.0F / m_samples);
        const std::array<float, 4> values{mean.x, mean.y, mean.z, covered};
        std::ranges::copy(values, m_picture.begin() + std::ptrdiff_t(pixel * 4));
    }

    Vector LightAlong(Ray ray, Chance& chance, float& far) const
    {
        constexpr int Bounces = 3;
        const float pixelAngle =
            (m_scene.camera.right - m_scene.camera.left) / m_width / (m_scene.camera.depth - m_scene.camera.eye.y);
        Vector sum, kept{1, 1, 1};
        for (int bounce = 0; bounce < Bounces; ++bounce)
        {
            const Hit hit = m_tree.Meet(ray, Farthest, false);
            if (hit.triangle < 0)
                return bounce == 0 ? sum : sum + kept * Sky(ray.to);
            if (bounce == 0)
            {
                far = hit.far;
                const float behind = std::max(0.0F, (ray.from + ray.to * far).y - m_scene.camera.depth - 300.0F);
                const float clear = std::exp(-behind / MistReach);
                sum = MistLight * (1 - clear);
                kept = kept * clear;
            }
            const Surface surface = SurfaceAt(ray, hit, bounce == 0 ? hit.far * pixelAngle : 8.0F);
            sum = sum + kept * Direct(surface, ray, chance);
            kept = kept * surface.color;
            ray = {surface.at, Scattered(surface.normal, chance)};
            if (Dot(ray.to, surface.flat) <= 0)
                return sum;
        }
        return sum;
    }

    [[nodiscard]] Surface SurfaceAt(const Ray& ray, const Hit& hit, float pixel) const
    {
        const Triangle& triangle = m_scene.triangles[hit.triangle];
        const Texture& texture = m_scene.textures[int(triangle.texture)];
        const Corner &a = triangle.corners[0], &b = triangle.corners[1], &c = triangle.corners[2];
        const float toB = hit.toB, toC = hit.toC, toA = 1 - toB - toC;
        const float u = a.u * toA + b.u * toB + c.u * toC, v = a.v * toA + b.v * toB + c.v * toC;
        const Vector alongB = b.at - a.at, alongC = c.at - a.at, across = Cross(alongB, alongC);
        const float bu = b.u - a.u, bv = b.v - a.v, cu = c.u - a.u, cv = c.v - a.v, turned = bu * cv - cu * bv;
        const float texels = std::abs(turned) * texture.levels[0].width * texture.levels[0].height;
        const float density = std::sqrt(texels / std::max(Length(across), 1e-6F));
        const float level = std::log2(std::max(density * pixel * 0.8F, 1e-6F));
        const Color color = Sample(texture, u, v, level);
        Surface surface{};
        surface.flat = Unit(across);
        if (Dot(surface.flat, ray.to) > 0)
            surface.flat = surface.flat * -1.0F;
        surface.normal = Unit(a.normal * toA + b.normal * toB + c.normal * toC);
        if (Dot(surface.normal, surface.flat) < 0)
            surface.normal = surface.normal * -1.0F;
        if (texture.relief > 0 && std::abs(turned) > 1e-9F)
        {
            // The texture's light parts stand out and its dark ones are deep.
            const Vector alongU = (alongB * cv - alongC * bv) * (1 / turned);
            const Vector alongV = (alongC * bu - alongB * cu) * (1 / turned);
            const float coarse = std::max(level, 1.0F) + 0.5F, step = std::exp2(coarse);
            const float stepU = step / texture.levels[0].width, stepV = step / texture.levels[0].height;
            const auto height = [&](float du, float dv) { return Gray(Sample(texture, u + du, v + dv, coarse)); };
            const float rises = (height(stepU, 0) - height(-stepU, 0)) / (2 * stepU) * texture.relief;
            const float falls = (height(0, stepV) - height(0, -stepV)) / (2 * stepV) * texture.relief;
            const Vector normal = surface.normal, slopeU = Cross(alongV, normal), slopeV = Cross(normal, alongU);
            const float area = Dot(normal, Cross(alongU, alongV));
            if (std::abs(area) > 1e-6F)
            {
                Vector slope = (slopeU * rises + slopeV * falls) * (1 / area);
                const float steep = Length(slope);
                constexpr float Steepest = 1.1F;
                slope = slope * (steep > Steepest ? Steepest / steep : 1.0F);
                surface.normal = Unit(normal - slope);
            }
        }
        surface.at = ray.from + ray.to * hit.far + surface.flat * 0.05F;
        // The game's textures are dark; the square is about what a screen does to them.
        surface.color = Vector{color[0] * color[0], color[1] * color[1], color[2] * color[2]} * 1.7F;
        surface.color = Least(surface.color, {0.85F, 0.85F, 0.85F});
        surface.shine = texture.shine * std::clamp(Gray(color) * 2.2F, 0.05F, 1.0F);
        return surface;
    }

    Vector Direct(const Surface& surface, const Ray& ray, Chance& chance) const
    {
        const float around = 2 * Pi * chance.Next(), out = std::sqrt(chance.Next()) * SunSize;
        const Vector side = Unit(Cross(Sun, {0, 0, 1})), up = Cross(side, Sun);
        const Vector toSun = Unit(Sun + side * (std::cos(around) * out) + up * (std::sin(around) * out));
        // The clouds let the sun through over the gate, and the walls at its sides stay in the shade.
        const float beside = (surface.at.x - m_scene.camera.eye.x) / OpenSky;
        const float behind = std::max(0.0F, surface.at.y - m_scene.camera.depth - 200.0F) / OpenSky;
        const float sun =
            (Shade + (1 - Shade) * std::exp(-beside * beside * beside * beside)) * std::exp(-behind * behind);
        Vector light = Reflected(surface, ray, toSun, SunLight * sun, Farthest);
        const auto& lamps = Lamps();
        const Lamp& lamp = lamps[std::min(lamps.size() - 1, std::size_t(chance.Next() * lamps.size()))];
        const float turnedBy = 2 * Pi * chance.Next(), high = 2 * chance.Next() - 1, wide = std::sqrt(1 - high * high);
        const Vector point =
            lamp.at + Vector{std::cos(turnedBy) * wide, std::sin(turnedBy) * wide, high} * lamp.size - surface.at;
        const float far = Length(point);
        const float reach = float(lamps.size()) / (1 + far * far / 10000.0F);
        return light + Reflected(surface, ray, point * (1 / far), lamp.light * reach, far);
    }

    Vector Reflected(const Surface& surface, const Ray& ray, Vector to, Vector light, float limit) const
    {
        const float facing = Dot(surface.normal, to);
        if (facing <= 0 || Dot(surface.flat, to) <= 0 || m_tree.Meet({surface.at, to}, limit, true).triangle >= 0)
            return {};
        constexpr float Polish = 22.0F;
        const Vector half = Unit(to - ray.to);
        const float glint =
            surface.shine * (Polish + 8) / 8 * std::pow(std::max(0.0F, Dot(surface.normal, half)), Polish);
        const Vector metal = surface.color * 0.7F + Vector{0.10F, 0.095F, 0.085F};
        return light * (surface.color + metal * glint) * facing;
    }

    static Vector Scattered(Vector normal, Chance& chance)
    {
        const float around = 2 * Pi * chance.Next(), high = 2 * chance.Next() - 1, wide = std::sqrt(1 - high * high);
        return Unit(normal * 1.0001F + Vector{std::cos(around) * wide, std::sin(around) * wide, high});
    }

    static Vector Sky(Vector to)
    {
        const float up = std::clamp(to.z * 0.5F + 0.5F, 0.0F, 1.0F), front = std::clamp(0.5F - to.y * 0.5F, 0.0F, 1.0F);
        return Vector{0.22F, 0.245F, 0.31F} * (0.25F + 0.9F * up) * (0.45F + 0.75F * front);
    }

    // The besiegers' fire in front of the gate, and those of the courtyard: two behind the gate and two at the far
    // wall.
    static const std::vector<Lamp>& Lamps()
    {
        static const std::vector<Lamp> All{{{9120, 10850, 330}, 30, {10.0F, 6.3F, 3.0F}},
                                           {{9130, 11900, 480}, 30, {6.0F, 3.0F, 1.0F}},
                                           {{9670, 11900, 480}, 30, {6.0F, 3.0F, 1.0F}},
                                           {{9170, 15500, 560}, 60, {80.0F, 40.0F, 13.0F}},
                                           {{9630, 15500, 560}, 60, {80.0F, 40.0F, 13.0F}}};
        return All;
    }

    static constexpr float SunSize = 0.04F, OpenSky = 340.0F, Shade = 0.15F;
    static constexpr float MistReach = 5200.0F;
    static constexpr Vector Sun{-0.688F, -0.447F, 0.572F};
    static constexpr Vector SunLight{4.6F, 3.5F, 2.2F}, MistLight{0.06F, 0.042F, 0.028F};
    const Scene& m_scene;
    Tree m_tree;
    int m_width, m_height, m_samples;
    std::vector<float> m_picture;
};
} // namespace

int main(int count, char** arguments)
{
    if (count != 6)
        return 1;
    const Scene scene = ReadScene(arguments[1]);
    View view(scene, std::atoi(arguments[3]), std::atoi(arguments[4]), std::atoi(arguments[5]));
    const std::vector<float>& picture = view.Draw();
    std::FILE* file = std::fopen(arguments[2], "wb");
    if (file == nullptr || std::fwrite(picture.data(), sizeof(float), picture.size(), file) != picture.size())
        return 1;
    return std::fclose(file);
}
