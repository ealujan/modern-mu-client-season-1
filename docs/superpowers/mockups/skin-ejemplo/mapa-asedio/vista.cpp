// vista.cpp: draws a scene of mapa-asedio.py from straight above, orthographic, `size` pixels a side for the map's 256
// cells: vista <scene> <picture> <size>. North is up, as in the game's own picture of the siege, so a cell is always at
// (x, 256 - y). The picture is raw RGB. The sun stands in the northwest; the light is the map's.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

namespace
{
constexpr int Cells = 256;
constexpr int WaterTile = 5;
constexpr int NoTile = 255;
constexpr float CellSide = 100.0F;
constexpr int Workers = 3;
using Color = std::array<float, 4>;

struct Level
{
    int width = 0;
    int height = 0;
    std::vector<float> texels;
};
using Texture = std::vector<Level>;

// A corner of a triangle: its place, normal and texture coordinates.
struct Corner
{
    float x, y, z, nx, ny, nz, u, v;
};
struct Triangle
{
    float texture;
    Corner corners[3];
};
static_assert(sizeof(Triangle) == 25 * sizeof(float));

struct Scene
{
    std::vector<Texture> textures;
    std::vector<Triangle> triangles;
    std::vector<std::uint8_t> lower, upper;
    std::vector<float> alpha, heights, light;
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
                float sum = 0;
                for (int corner = 0; corner < 4; ++corner)
                {
                    const int fromX = std::min(x * 2 + corner % 2, from.width - 1);
                    const int fromY = std::min(y * 2 + corner / 2, from.height - 1);
                    sum += from.texels[(std::size_t(fromY) * from.width + fromX) * 4 + c];
                }
                half.texels[(std::size_t(y) * half.width + x) * 4 + c] = sum / 4;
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
    scene.textures.resize(counts[0]);
    for (Texture& texture : scene.textures)
    {
        std::array<std::int32_t, 2> size{};
        Read(file, size.data(), 2);
        std::vector<std::uint8_t> bytes(std::size_t(size[0]) * size[1] * 4);
        Read(file, bytes.data(), bytes.size());
        Level level{size[0], size[1], std::vector<float>(bytes.size())};
        std::ranges::transform(bytes, level.texels.begin(), [](std::uint8_t byte) { return byte / 255.0F; });
        texture.push_back(std::move(level));
        while (texture.back().width > 1 || texture.back().height > 1)
            texture.push_back(Halved(texture.back()));
    }
    scene.triangles.resize(counts[1]);
    Read(file, scene.triangles.data(), scene.triangles.size());
    constexpr std::size_t Grid = std::size_t(Cells) * Cells;
    scene.lower.resize(Grid), scene.upper.resize(Grid), scene.alpha.resize(Grid), scene.heights.resize(Grid);
    scene.light.resize(Grid * 3);
    Read(file, scene.lower.data(), Grid);
    Read(file, scene.upper.data(), Grid);
    Read(file, scene.alpha.data(), Grid);
    Read(file, scene.heights.data(), Grid);
    Read(file, scene.light.data(), Grid * 3);
    std::fclose(file);
    return scene;
}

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
        const float share = (corner % 2 ? alongX : 1 - alongX) * (corner / 2 ? alongY : 1 - alongY);
        for (int c = 0; c < 4; ++c)
            color[c] += share * level.texels[(std::size_t(y) * level.width + x) * 4 + c];
    }
    return color;
}

Color Sample(const Texture& texture, float u, float v, float level)
{
    level = std::clamp(level, 0.0F, float(texture.size()) - 1);
    const auto whole = std::size_t(level);
    Color color = Bilinear(texture[whole], u, v);
    if (whole + 1 < texture.size())
    {
        const Color next = Bilinear(texture[whole + 1], u, v);
        for (int c = 0; c < 4; ++c)
            color[c] += (next[c] - color[c]) * (level - whole);
    }
    return color;
}

// A value of the cells' corners, between them.
float Between(const std::vector<float>& grid, float x, float y, int channels = 1, int channel = 0)
{
    x = std::clamp(x, 0.0F, Cells - 1.001F), y = std::clamp(y, 0.0F, Cells - 1.001F);
    const int left = int(x), low = int(y);
    const float alongX = x - left, alongY = y - low;
    const auto at = [&](int i, int j) { return grid[(std::size_t(j) * Cells + i) * channels + channel]; };
    return (at(left, low) * (1 - alongX) + at(left + 1, low) * alongX) * (1 - alongY) +
           (at(left, low + 1) * (1 - alongX) + at(left + 1, low + 1) * alongX) * alongY;
}

class View
{
public:
    View(const Scene& scene, int size)
        : m_scene(scene), m_size(size), m_scale(float(size) / Cells), m_color(std::size_t(size) * size * 3),
          m_normal(m_color.size()), m_height(std::size_t(size) * size), m_water(m_height.size()),
          m_picture(m_color.size())
    {
    }

    const std::vector<std::uint8_t>& Draw()
    {
        InRows([this](int y) { DrawGround(y); });
        InBands([this](int first, int last) { DrawObjects(first, last); });
        InRows([this](int y) { Light(y); });
        return m_picture;
    }

private:
    template <typename Work> void InBands(Work work)
    {
        std::vector<std::jthread> workers;
        for (int band = 0; band < Workers; ++band)
            workers.emplace_back([=, this] { work(m_size * band / Workers, m_size * (band + 1) / Workers); });
    }
    template <typename Work> void InRows(Work work)
    {
        InBands(
            [work](int first, int last)
            {
                for (int y = first; y < last; ++y)
                    work(y);
            });
    }

    // The two layers of the ground, as the client mixes them, and its slope.
    void DrawGround(int row)
    {
        const float y = std::min(Cells - 0.001F, Cells - (row + 0.5F) / m_scale);
        for (int column = 0; column < m_size; ++column)
        {
            const float x = (column + 0.5F) / m_scale;
            const std::size_t pixel = std::size_t(row) * m_size + column;
            const std::size_t cell = std::size_t(int(y)) * Cells + int(x);
            const auto tile = [&](int index)
            {
                constexpr int Tiles = 14, Earth = 2;
                constexpr float TexelsPerCell = 64.0F;
                const Texture& texture = m_scene.textures[index < Tiles ? index : Earth];
                return Sample(texture, x * TexelsPerCell / texture[0].width, y * TexelsPerCell / texture[0].height,
                              std::log2(TexelsPerCell / m_scale));
            };
            Color color = tile(m_scene.lower[cell]);
            const float alpha = Between(m_scene.alpha, x, y);
            m_water[pixel] = m_scene.lower[cell] == WaterTile;
            if (m_scene.upper[cell] != NoTile && alpha > 0)
            {
                const Color over = tile(m_scene.upper[cell]);
                for (int c = 0; c < 3; ++c)
                    color[c] += (over[c] - color[c]) * alpha;
                if (alpha > 0.5F)
                    m_water[pixel] = m_scene.upper[cell] == WaterTile;
            }
            const auto height = [&](float atX, float atY) { return Between(m_scene.heights, atX, atY) / CellSide; };
            Put(pixel, color, height(x, y) * CellSide,
                {height(x - 0.5F, y) - height(x + 0.5F, y), height(x, y - 0.5F) - height(x, y + 0.5F), 1});
        }
    }

    void Put(std::size_t pixel, const Color& color, float height, std::array<float, 3> normal)
    {
        const float length = std::hypot(normal[0], normal[1], normal[2]) * (normal[2] < 0 ? -1.0F : 1.0F);
        m_height[pixel] = height;
        for (int c = 0; c < 3; ++c)
        {
            m_color[pixel * 3 + c] = color[c];
            m_normal[pixel * 3 + c] = length == 0 ? 0 : normal[c] / length;
        }
    }

    void DrawObjects(int firstRow, int lastRow)
    {
        for (const Triangle& triangle : m_scene.triangles)
            DrawTriangle(triangle, firstRow, lastRow);
    }

    void DrawTriangle(const Triangle& triangle, int firstRow, int lastRow)
    {
        constexpr float SeeThrough = 0.4F, Blurriest = 4.0F, Flat = 1e-6F;
        const Corner *a = &triangle.corners[0], *b = a + 1, *c = a + 2;
        const auto column = [&](const Corner* corner) { return corner->x / CellSide * m_scale; };
        const auto row = [&](const Corner* corner) { return (Cells - corner->y / CellSide) * m_scale; };
        const float ax = column(a), bx = column(b) - ax, cx = column(c) - ax;
        const float ay = row(a), by = row(b) - ay, cy = row(c) - ay;
        const float area = bx * cy - cx * by;
        if (std::abs(area) < Flat)
            return;
        const Texture& texture = m_scene.textures[int(triangle.texture)];
        const float texels = std::abs((b->u - a->u) * (c->v - a->v) - (c->u - a->u) * (b->v - a->v)) *
                             texture[0].width * texture[0].height;
        const float level = std::min(0.5F * std::log2(std::max(texels / std::abs(area), Flat)), Blurriest);
        const int top = std::max(firstRow, int(std::floor(ay + std::min({0.0F, by, cy}))));
        const int bottom = std::min(lastRow - 1, int(std::ceil(ay + std::max({0.0F, by, cy}))));
        const int left = std::max(0, int(std::floor(ax + std::min({0.0F, bx, cx}))));
        const int right = std::min(m_size - 1, int(std::ceil(ax + std::max({0.0F, bx, cx}))));
        for (int y = top; y <= bottom; ++y)
            for (int x = left; x <= right; ++x)
            {
                const float px = x + 0.5F - ax, py = y + 0.5F - ay;
                const float toB = (px * cy - cx * py) / area, toC = (bx * py - px * by) / area, toA = 1 - toB - toC;
                if (toA < 0 || toB < 0 || toC < 0)
                    continue;
                const auto mixed = [&](float Corner::*field)
                { return toA * (a->*field) + toB * (b->*field) + toC * (c->*field); };
                const std::size_t pixel = std::size_t(y) * m_size + x;
                const float height = mixed(&Corner::z);
                if (height <= m_height[pixel])
                    continue;
                const Color color = Sample(texture, mixed(&Corner::u), mixed(&Corner::v), level);
                if (color[3] < SeeThrough)
                    continue;
                Put(pixel, color, height, {mixed(&Corner::nx), mixed(&Corner::ny), mixed(&Corner::nz)});
                m_water[pixel] = 0;
            }
    }

    [[nodiscard]] float HeightAt(int x, int y, float outside) const
    {
        const bool inside = x >= 0 && y >= 0 && x < m_size && y < m_size;
        return inside ? m_height[std::size_t(y) * m_size + x] / CellSide * m_scale : outside;
    }

    // How much of the sun reaches a pixel past what stands towards it: 0 to 1.
    [[nodiscard]] float SunAt(int column, int row, float height) const
    {
        const float across = std::hypot(Sun[0], Sun[1]);
        float lit = 1;
        for (float far = 1.5F; far < m_scale * 9 && lit > 0; far += std::max(1.0F, far * 0.06F))
        {
            const float over =
                HeightAt(int(column + 0.5F + Sun[0] / across * far), int(row + 0.5F - Sun[1] / across * far), height) -
                (height + far * Sun[2] / across);
            if (over > 0)
                lit = std::min(lit, std::max(0.0F, 1 - over / (0.04F * far + 0.6F)));
        }
        return lit;
    }

    // How much of the sky a pixel sees: 0 to 1.
    [[nodiscard]] float SkyAt(int column, int row, float height) const
    {
        constexpr int Directions = 12;
        float seen = 0;
        for (int direction = 0; direction < Directions; ++direction)
        {
            // Each pixel looks a little to the side of its neighbours, which hides the few directions.
            const float angle = float(direction) * 0.5236F + float((column * 7 + row * 13) % 6) * 0.087F;
            float steepest = 0;
            for (float far = m_scale * 0.12F; far < m_scale * 3.2F; far *= 1.7F)
                steepest = std::max(
                    steepest,
                    (HeightAt(int(column + std::cos(angle) * far), int(row + std::sin(angle) * far), height) - height) /
                        far);
            seen += 1 - steepest / std::hypot(1.0F, steepest);
        }
        return seen / Directions;
    }

    void Light(int row)
    {
        constexpr std::array<float, 3> SkyColor{0.92F, 0.95F, 1.02F}, SunColor{1.75F, 1.62F, 1.36F};
        constexpr std::array<float, 3> Water{0.13F, 0.25F, 0.38F};
        const float y = Cells - (row + 0.5F) / m_scale;
        for (int column = 0; column < m_size; ++column)
        {
            const std::size_t pixel = std::size_t(row) * m_size + column;
            const float height = m_height[pixel] / CellSide * m_scale;
            const float sun = SunAt(column, row, height), sky = SkyAt(column, row, height);
            const float* color = &m_color[pixel * 3];
            const float* normal = &m_normal[pixel * 3];
            const float facing = std::max(0.0F, normal[0] * Sun[0] + normal[1] * Sun[1] + normal[2] * Sun[2]);
            const float gray = (color[0] + color[1] + color[2]) / 3;
            for (int c = 0; c < 3; ++c)
            {
                const float map = Between(m_scene.light, (column + 0.5F) / m_scale, y, 3, c);
                const float light = (SkyColor[c] * (0.35F + 0.65F * sky) +
                                     SunColor[c] * facing * (0.25F + 0.75F * sun) * (0.6F + 0.4F * sky)) *
                                    (0.8F + 0.3F * map);
                float shown = (m_water[pixel] ? Water[c] * (0.55F + 1.5F * gray) : color[c]) * light;
                shown /= 1 + shown * shown * 0.1F;
                if (shown > 0.8F)
                    shown = 0.8F + 0.2F * (1 - std::exp((0.8F - shown) / 0.2F));
                m_picture[pixel * 3 + c] = std::uint8_t(255 * std::clamp(shown, 0.0F, 1.0F));
            }
        }
    }

    static constexpr std::array<float, 3> Sun{-0.497F, 0.542F, 0.678F};
    const Scene& m_scene;
    int m_size;
    float m_scale;
    std::vector<float> m_color, m_normal, m_height;
    std::vector<std::uint8_t> m_water, m_picture;
};
} // namespace

int main(int count, char** arguments)
{
    if (count != 4)
        return 1;
    const Scene scene = ReadScene(arguments[1]);
    View view(scene, std::atoi(arguments[3]));
    const std::vector<std::uint8_t>& picture = view.Draw();
    std::FILE* file = std::fopen(arguments[2], "wb");
    if (file == nullptr || std::fwrite(picture.data(), 1, picture.size(), file) != picture.size())
        return 1;
    return std::fclose(file);
}
