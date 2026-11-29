#include "Cli/JsonView.h"

#include "Cli/ErrorCode.h"
#include "Core/Expected.h"
#include "Data/Terrain/TerrainAttributesFile.h"
#include "Data/Terrain/TerrainGrid.h"
#include "Data/Terrain/TerrainHeightsFile.h"
#include "Data/Terrain/TerrainMappingFile.h"
#include "Data/Terrain/TerrainObjects.h"
#include "Data/Terrain/TerrainObjectsFile.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "ServerData/ServerAttributesFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTableFile.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <initializer_list>
#include <limits>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace Client::Cli
{
namespace
{
using nlohmann::json;

constexpr std::size_t FloatBitsDigits = 8;
constexpr std::size_t FloatTextSize = 32;
constexpr int HexBase = 16;
constexpr int LargestByte = 255;
constexpr std::array<std::string_view, 4> ObjectFields{"type", "position", "angle", "scale"};
constexpr std::array<std::string_view, 9> GateFields{"flag", "map",    "x1",        "y1",   "x2",
                                                     "y2",   "target", "direction", "level"};

// Every key of `view` is one of `fields`, and every field is there.
std::optional<std::string> ExactFields(const json& view, std::span<const std::string_view> fields)
{
    if (!view.is_object())
    {
        return "not an object";
    }
    for (const auto& [key, value] : view.items())
    {
        if (std::ranges::find(fields, key) == fields.end())
        {
            return "\"" + key + "\" is not a field";
        }
    }
    for (const std::string_view field : fields)
    {
        if (!view.contains(field))
        {
            return "\"" + std::string(field) + "\" is missing";
        }
    }
    return std::nullopt;
}

Core::Expected<int, std::string> IntegerOf(const json& view, std::string_view field, long long smallest,
                                           long long largest)
{
    const json& value = view.at(field);
    const std::string name = "\"" + std::string(field) + "\"";
    if (!value.is_number_integer())
    {
        return Core::Unexpected(name + " is not an integer");
    }
    const bool fits = value.is_number_unsigned()
                          ? value.get<std::uint64_t>() <= static_cast<std::uint64_t>(largest)
                          : value.get<long long>() >= smallest && value.get<long long>() <= largest;
    if (!fits)
    {
        return Core::Unexpected(name + " is not in " + std::to_string(smallest) + ".." + std::to_string(largest));
    }
    return static_cast<int>(value.get<long long>());
}

Core::Expected<int, std::string> IntOf(const json& view, std::string_view field)
{
    return IntegerOf(view, field, std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
}

Core::Expected<std::array<float, 3>, std::string> TripleOf(const json& view, std::string_view field)
{
    const json& triple = view.at(field);
    if (!triple.is_array() || triple.size() != 3)
    {
        return Core::Unexpected("\"" + std::string(field) + "\" is not three numbers");
    }
    std::array<float, 3> values{};
    for (std::size_t axis = 0; axis < values.size(); ++axis)
    {
        auto value = FloatFromView(triple[axis]);
        if (!value.HasValue())
        {
            return Core::Unexpected("\"" + std::string(field) + "\": " + value.Error());
        }
        values[axis] = value.Value();
    }
    return values;
}

json TripleView(const std::array<float, 3>& values)
{
    return json::array({FloatView(values[0]), FloatView(values[1]), FloatView(values[2])});
}

std::vector<std::string_view> SpawnFields(int arrangement)
{
    std::vector<std::string_view> fields{"type", "map", "distance", "x", "y", "direction"};
    if (ServerData::HasArea(arrangement))
    {
        fields.insert(fields.end(), {"x2", "y2", "count"});
    }
    return fields;
}

json GateFieldsView(const std::array<int, GateFields.size()>& values)
{
    json view = json::object();
    for (std::size_t field = 0; field < GateFields.size(); ++field)
    {
        view[std::string(GateFields[field])] = values[field];
    }
    return view;
}

Core::Expected<std::array<int, GateFields.size()>, std::string> GateFieldsOf(const json& view, long long largest)
{
    if (auto wrong = ExactFields(view, GateFields))
    {
        return Core::Unexpected(*wrong);
    }
    std::array<int, GateFields.size()> values{};
    for (std::size_t field = 0; field < GateFields.size(); ++field)
    {
        const long long smallest = largest == LargestByte ? 0 : std::numeric_limits<int>::min();
        auto value = IntegerOf(view, GateFields[field], smallest, largest);
        if (!value.HasValue())
        {
            return Core::Unexpected(value.Error());
        }
        values[field] = value.Value();
    }
    return values;
}

std::string Slashed(std::string name)
{
    std::ranges::replace(name, '\\', '/');
    return name;
}
} // namespace

std::optional<std::vector<std::string>> PointerTokens(std::string_view pointer)
{
    if (pointer.empty() || pointer.front() != '/')
    {
        return std::nullopt;
    }
    std::vector<std::string> tokens;
    std::string token;
    for (std::size_t at = 1; at <= pointer.size(); ++at)
    {
        if (at == pointer.size() || pointer[at] == '/')
        {
            tokens.push_back(std::move(token));
            token.clear();
            continue;
        }
        if (pointer[at] != '~')
        {
            token += pointer[at];
            continue;
        }
        if (at + 1 == pointer.size() || (pointer[at + 1] != '0' && pointer[at + 1] != '1'))
        {
            return std::nullopt;
        }
        token += pointer[at + 1] == '0' ? '~' : '/';
        ++at;
    }
    return tokens;
}

std::optional<std::size_t> ArrayIndex(std::string_view token)
{
    if (token.empty() || (token.size() > 1 && token.front() == '0'))
    {
        return std::nullopt;
    }
    std::size_t index = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), index);
    if (error != std::errc() || end != token.data() + token.size())
    {
        return std::nullopt;
    }
    return index;
}

Core::Expected<json, ErrorCode> Follow(const json& root, std::span<const std::string> tokens)
{
    const json* value = &root;
    for (const std::string& token : tokens)
    {
        if (value->is_object() && value->contains(token))
        {
            value = &(*value)[token];
            continue;
        }
        const std::optional<std::size_t> index = value->is_array() ? ArrayIndex(token) : std::nullopt;
        if (!index || *index >= value->size())
        {
            return Core::Unexpected(ErrorCode::PointerNotFound);
        }
        value = &(*value)[*index];
    }
    return json(*value);
}

namespace
{
std::optional<std::uint8_t> ByteOf(std::string_view token)
{
    const std::optional<std::size_t> index = ArrayIndex(token);
    if (!index || *index > LargestByte)
    {
        return std::nullopt;
    }
    return static_cast<std::uint8_t>(*index);
}

json WorldsView(const Document::DocumentState& state)
{
    json worlds = json::object();
    for (const auto& [number, world] : state.worlds)
    {
        worlds[std::to_string(number)] = WorldView(world);
    }
    return worlds;
}

Core::Expected<json, ErrorCode> ResolveWorld(const Document::DocumentState& state, std::span<const std::string> tokens)
{
    if (tokens.empty())
    {
        return WorldsView(state);
    }
    const std::optional<std::uint8_t> number = ByteOf(tokens[0]);
    const auto world = number ? state.worlds.find(*number) : state.worlds.end();
    if (world == state.worlds.end())
    {
        return Core::Unexpected(ErrorCode::PointerNotFound);
    }
    if (tokens.size() >= 2 && tokens[1] == "objects")
    {
        return Follow(ObjectsView(world->second), tokens.subspan(2));
    }
    if (tokens.size() >= 2 && tokens[1] == "cells")
    {
        const std::optional<std::uint8_t> x = tokens.size() >= 4 ? ByteOf(tokens[2]) : std::nullopt;
        const std::optional<std::uint8_t> y = tokens.size() >= 4 ? ByteOf(tokens[3]) : std::nullopt;
        if (!x || !y)
        {
            return Core::Unexpected(ErrorCode::PointerNotFound);
        }
        return Follow(CellView(world->second, *x, *y), tokens.subspan(4));
    }
    return Follow(WorldView(world->second), tokens.subspan(1));
}

template <typename Layer> json CellOf(const Layer* layer, std::size_t cell)
{
    return layer == nullptr ? json(nullptr) : json((*layer)[cell]);
}
} // namespace

json FloatView(float value)
{
    if (!std::isfinite(value))
    {
        return std::format("0x{:08X}", std::bit_cast<std::uint32_t>(value));
    }
    std::array<char, FloatTextSize> text{};
    const auto written = std::to_chars(text.data(), text.data() + text.size(), value);
    double shortest = 0.0;
    std::from_chars(text.data(), written.ptr, shortest);
    return shortest;
}

Core::Expected<float, std::string> FloatFromView(const json& view)
{
    if (view.is_number())
    {
        const double value = view.get<double>();
        if (!(value >= -std::numeric_limits<float>::max() && value <= std::numeric_limits<float>::max()))
        {
            return Core::Unexpected(std::string("does not fit a float"));
        }
        return static_cast<float>(value);
    }
    if (view.is_string())
    {
        const std::string& text = view.get_ref<const std::string&>();
        std::uint32_t bits = 0;
        const char* digits = text.data() + 2;
        const auto [end, error] = text.size() == 2 + FloatBitsDigits && text.starts_with("0x")
                                      ? std::from_chars(digits, text.data() + text.size(), bits, HexBase)
                                      : std::from_chars_result{digits, std::errc::invalid_argument};
        if (error == std::errc() && end == text.data() + text.size())
        {
            return std::bit_cast<float>(bits);
        }
    }
    return Core::Unexpected(std::string("is neither a number nor \"0x\" and eight hex digits"));
}

json ObjectView(const Data::Terrain::TerrainObject& object)
{
    return {{"type", object.type},
            {"position", TripleView(object.position)},
            {"angle", TripleView(object.angle)},
            {"scale", FloatView(object.scale)}};
}

Core::Expected<Data::Terrain::TerrainObject, std::string> ObjectFromView(const json& view)
{
    if (auto wrong = ExactFields(view, ObjectFields))
    {
        return Core::Unexpected(*wrong);
    }
    auto type =
        IntegerOf(view, "type", std::numeric_limits<std::int16_t>::min(), std::numeric_limits<std::int16_t>::max());
    auto position = TripleOf(view, "position");
    auto angle = TripleOf(view, "angle");
    auto scale = FloatFromView(view.at("scale"));
    if (!type.HasValue())
    {
        return Core::Unexpected(type.Error());
    }
    if (!position.HasValue())
    {
        return Core::Unexpected(position.Error());
    }
    if (!angle.HasValue())
    {
        return Core::Unexpected(angle.Error());
    }
    if (!scale.HasValue())
    {
        return Core::Unexpected("\"scale\": " + scale.Error());
    }
    Data::Terrain::TerrainObject object;
    object.type = static_cast<std::int16_t>(type.Value());
    object.position = position.Value();
    object.angle = angle.Value();
    object.scale = scale.Value();
    return object;
}

json ObjectsView(const Document::World& world)
{
    json objects = json::array();
    if (world.objects)
    {
        for (const Data::Terrain::TerrainObject& object : world.objects->objects)
        {
            objects.push_back(ObjectView(object));
        }
    }
    return objects;
}

json SpawnView(const ServerData::MonsterSpawn& spawn, int arrangement)
{
    json view{{"type", spawn.type}, {"map", spawn.map}, {"distance", spawn.distance},
              {"x", spawn.x},       {"y", spawn.y},     {"direction", spawn.direction}};
    if (ServerData::HasArea(arrangement))
    {
        view["x2"] = spawn.x2;
        view["y2"] = spawn.y2;
        view["count"] = spawn.count;
    }
    return view;
}

Core::Expected<ServerData::MonsterSpawn, std::string> SpawnFromView(const json& view, int arrangement)
{
    const std::vector<std::string_view> fields = SpawnFields(arrangement);
    if (auto wrong = ExactFields(view, fields))
    {
        return Core::Unexpected(*wrong);
    }
    ServerData::MonsterSpawn spawn;
    const std::array<std::pair<std::string_view, int*>, 9> targets{{
        {"type", &spawn.type},
        {"map", &spawn.map},
        {"distance", &spawn.distance},
        {"x", &spawn.x},
        {"y", &spawn.y},
        {"direction", &spawn.direction},
        {"x2", &spawn.x2},
        {"y2", &spawn.y2},
        {"count", &spawn.count},
    }};
    for (const auto& [field, target] : targets)
    {
        if (std::ranges::find(fields, field) == fields.end())
        {
            continue;
        }
        auto value = IntOf(view, field);
        if (!value.HasValue())
        {
            return Core::Unexpected(value.Error());
        }
        *target = value.Value();
    }
    return spawn;
}

json SpawnsView(const ServerData::MonsterSetBaseFile& spawns)
{
    json sections = json::array();
    for (const ServerData::MonsterSetBaseSection& section : spawns.Sections())
    {
        json rows = json::array();
        for (const ServerData::MonsterSpawn& spawn : section.spawns)
        {
            rows.push_back(SpawnView(spawn, section.arrangement));
        }
        sections.push_back({{"arrangement", section.arrangement}, {"spawns", std::move(rows)}});
    }
    return sections;
}

json GateView(const Document::GateSides& gate)
{
    json view{{"server", nullptr}, {"client", nullptr}};
    if (gate.server)
    {
        const ServerData::ServerGate& server = *gate.server;
        view["server"] = GateFieldsView({server.flag, server.map, server.x1, server.y1, server.x2, server.y2,
                                         server.target, server.direction, server.level});
    }
    if (gate.client)
    {
        const Tables::GateRecord& client = *gate.client;
        view["client"] = GateFieldsView({client.flag, client.map, client.x1, client.y1, client.x2, client.y2,
                                         client.target, client.direction, client.level});
    }
    return view;
}

Core::Expected<Document::GateSides, std::string> GateFromView(const json& view, int number)
{
    constexpr std::array<std::string_view, 2> Sides{"server", "client"};
    if (auto wrong = ExactFields(view, Sides))
    {
        return Core::Unexpected(*wrong);
    }
    Document::GateSides gate;
    if (!view["server"].is_null())
    {
        auto server = GateFieldsOf(view["server"], std::numeric_limits<int>::max());
        if (!server.HasValue())
        {
            return Core::Unexpected("\"server\": " + server.Error());
        }
        const auto& v = server.Value();
        gate.server = ServerData::ServerGate{number, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]};
    }
    if (!view["client"].is_null())
    {
        auto client = GateFieldsOf(view["client"], LargestByte);
        if (!client.HasValue())
        {
            return Core::Unexpected("\"client\": " + client.Error());
        }
        const auto& v = client.Value();
        const auto byte = [](int value) { return static_cast<std::uint8_t>(value); };
        gate.client = Tables::GateRecord{byte(v[0]), byte(v[1]), byte(v[2]), byte(v[3]), byte(v[4]),
                                         byte(v[5]), byte(v[6]), byte(v[7]), byte(v[8])};
    }
    return gate;
}

json GatesView(const Document::DocumentState& state)
{
    std::set<int> numbers;
    for (const ServerData::ServerGate& gate : state.serverGates.Gates())
    {
        numbers.insert(gate.number);
    }
    for (std::size_t number = 0; number < state.clientGates.gates.size(); ++number)
    {
        if (state.clientGates.gates[number] != Tables::GateRecord{})
        {
            numbers.insert(static_cast<int>(number));
        }
    }
    json gates = json::object();
    for (const int number : numbers)
    {
        gates[std::to_string(number)] = GateView(Document::GateOf(state, number));
    }
    return gates;
}

json WorldView(const Document::World& world)
{
    json missing = json::array();
    const std::array<std::pair<Document::FileKind, bool>, 5> layers{{
        {Document::FileKind::Mapping, world.mapping != nullptr},
        {Document::FileKind::Attributes, world.attributes != nullptr},
        {Document::FileKind::Objects, world.objects.has_value()},
        {Document::FileKind::Heights, world.heights != nullptr},
        {Document::FileKind::ServerAttributes, world.serverAttributes != nullptr},
    }};
    for (const auto& [kind, present] : layers)
    {
        if (!present)
        {
            missing.push_back(Slashed(Document::OriginalName({kind, world.number})));
        }
    }
    return {{"maps", Document::MapsOf(world.number)},
            {"missing", std::move(missing)},
            {"objects", world.objects ? world.objects->objects.size() : 0}};
}

json CellView(const Document::World& world, std::uint8_t x, std::uint8_t y)
{
    const std::size_t cell = Data::Terrain::CellIndex(x, y);
    return {{"height", CellOf(world.heights ? &world.heights->heights : nullptr, cell)},
            {"tile1", CellOf(world.mapping ? &world.mapping->layer1 : nullptr, cell)},
            {"tile2", CellOf(world.mapping ? &world.mapping->layer2 : nullptr, cell)},
            {"alpha", CellOf(world.mapping ? &world.mapping->alpha : nullptr, cell)},
            {"client", CellOf(world.attributes ? &world.attributes->cells : nullptr, cell)},
            {"server", CellOf(world.serverAttributes ? &world.serverAttributes->cells : nullptr, cell)}};
}

Core::Expected<json, ErrorCode> Resolve(const Document::DocumentState& state, std::string_view pointer)
{
    const std::optional<std::vector<std::string>> tokens = PointerTokens(pointer);
    if (!tokens || tokens->empty())
    {
        return Core::Unexpected(ErrorCode::PointerNotFound);
    }
    const std::span<const std::string> rest = std::span(*tokens).subspan(1);
    const std::string& root = tokens->front();
    if (root == "worlds")
    {
        return ResolveWorld(state, rest);
    }
    if (root == "spawns")
    {
        return Follow(SpawnsView(state.spawns), rest);
    }
    if (root == "gates")
    {
        return Follow(GatesView(state), rest);
    }
    return Core::Unexpected(ErrorCode::PointerNotFound);
}

std::string PointerOf(std::initializer_list<std::string_view> tokens)
{
    std::string pointer;
    for (const std::string_view token : tokens)
    {
        pointer += '/';
        for (const char c : token)
        {
            pointer += c == '~' ? std::string("~0") : c == '/' ? std::string("~1") : std::string(1, c);
        }
    }
    return pointer;
}
} // namespace Client::Cli
