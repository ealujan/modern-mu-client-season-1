#include "Cli/PatchApply.h"

#include "Cli/ErrorCode.h"
#include "Cli/JsonView.h"
#include "Core/Expected.h"
#include "Document/Command.h"
#include "Document/Document.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "Document/GateCommands.h"
#include "Document/ObjectCommands.h"
#include "Document/SpawnCommands.h"
#include "ServerData/MonsterSetBaseFile.h"
#include "Tables/GateRecord.h"
#include "Tables/GateTable.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Cli
{
namespace
{
using nlohmann::json;

constexpr std::array<std::string_view, 4> Operations{"test", "replace", "add", "remove"};
constexpr std::size_t LargestWorld = 255;
// The parse errors of a token that is not an array's index.
constexpr int IndexWithALeadingZero = 106;
constexpr int IndexThatIsNotANumber = 109;

struct Failure
{
    ErrorCode code = ErrorCode::InvalidValue;
    std::string message;
};

enum class RootKind : std::uint8_t
{
    Objects,
    Spawns,
    Gates,
};

// The part of the view an operation patches, and its path below it.
struct Root
{
    RootKind kind = RootKind::Objects;
    std::uint8_t world = 0;
    std::vector<std::string> rest;
    std::string relative;
};

struct Operation
{
    std::string op;
    std::string path;
    Root root;
};

using Commands = std::vector<std::unique_ptr<Document::Command>>;

Core::Expected<Root, Failure> RootOf(const Document::DocumentState& state, const std::string& path)
{
    const std::optional<std::vector<std::string>> tokens = PointerTokens(path);
    if (!tokens)
    {
        return Core::Unexpected(Failure{ErrorCode::InvalidValue, "\"path\" is not a JSON Pointer"});
    }
    const std::span<const std::string> all(*tokens);
    if (all.size() >= 3 && all[0] == "worlds" && all[2] == "objects")
    {
        const std::optional<std::size_t> number = ArrayIndex(all[1]);
        const auto world = number && *number <= LargestWorld ? state.worlds.find(static_cast<std::uint8_t>(*number))
                                                             : state.worlds.end();
        if (world == state.worlds.end())
        {
            return Core::Unexpected(Failure{ErrorCode::PointerNotFound, "there is no world " + all[1]});
        }
        if (!world->second.objects)
        {
            return Core::Unexpected(
                Failure{ErrorCode::NotEditable, Document::OriginalName({Document::FileKind::Objects, world->first}) +
                                                    " is not in the originals"});
        }
        const std::size_t prefix = std::string("/worlds//objects").size() + all[1].size();
        return Root{RootKind::Objects, world->first, {all.begin() + 3, all.end()}, path.substr(prefix)};
    }
    if (!all.empty() && all[0] == "spawns")
    {
        return Root{RootKind::Spawns, 0, {all.begin() + 1, all.end()}, path.substr(std::string("/spawns").size())};
    }
    if (!all.empty() && all[0] == "gates")
    {
        return Root{RootKind::Gates, 0, {all.begin() + 1, all.end()}, path.substr(std::string("/gates").size())};
    }
    return Core::Unexpected(
        Failure{ErrorCode::NotEditable, "only /worlds/<N>/objects, /spawns and /gates take a patch"});
}

json RootView(const Document::DocumentState& state, const Root& root)
{
    switch (root.kind)
    {
    case RootKind::Objects:
        return ObjectsView(state.worlds.at(root.world));
    case RootKind::Spawns:
        return SpawnsView(state.spawns);
    case RootKind::Gates:
        break;
    }
    return GatesView(state);
}

// What an operation may change: an object, a spawn or a gate, whole or a field of it; a field is never added or
// removed alone.
std::optional<Failure> RefusedDepth(const Operation& operation)
{
    if (operation.op == "test")
    {
        return std::nullopt;
    }
    const std::vector<std::string>& rest = operation.root.rest;
    std::size_t row = 1;
    switch (operation.root.kind)
    {
    case RootKind::Objects:
        if (rest.empty())
        {
            return Failure{ErrorCode::NotEditable, "a world's objects change one at a time"};
        }
        break;
    case RootKind::Spawns:
        if (rest.size() < 3 || rest[1] != "spawns")
        {
            return Failure{ErrorCode::NotEditable,
                           "a section and its arrangement are not editable, only its spawns one at a time"};
        }
        row = 3;
        break;
    case RootKind::Gates:
        if (rest.empty())
        {
            return Failure{ErrorCode::NotEditable, "the gates change one at a time"};
        }
        break;
    }
    if (rest.size() > row && operation.op != "replace")
    {
        return Failure{
            ErrorCode::InvalidValue,
            "a field is replaced; it is added or removed only with its row" +
                std::string(operation.root.kind == RootKind::Gates ? ", and a gate's side is replaced with null" : "")};
    }
    return std::nullopt;
}

// ".../-" becomes the index past the end, so the change names the row it added.
void ResolveAppend(const Document::DocumentState& state, Operation& operation)
{
    std::vector<std::string>& rest = operation.root.rest;
    if (operation.op != "add" || rest.empty() || rest.back() != "-")
    {
        return;
    }
    std::optional<std::size_t> size;
    if (operation.root.kind == RootKind::Objects && rest.size() == 1)
    {
        size = state.worlds.at(operation.root.world).objects->objects.size();
    }
    const std::optional<std::size_t> section = rest.size() == 3 ? ArrayIndex(rest[0]) : std::nullopt;
    if (operation.root.kind == RootKind::Spawns && section && *section < state.spawns.Sections().size())
    {
        size = state.spawns.Sections()[*section].spawns.size();
    }
    if (!size)
    {
        return;
    }
    rest.back() = std::to_string(*size);
    const std::size_t cut = operation.path.size() - 1;
    operation.path = operation.path.substr(0, cut) + rest.back();
    operation.root.relative = operation.root.relative.substr(0, operation.root.relative.size() - 1) + rest.back();
}

Core::Expected<json, Failure> Patched(const json& before, const json& operation, const Operation& parsed)
{
    json single = operation;
    single["path"] = parsed.root.relative;
    try
    {
        return before.patch(json::array({std::move(single)}));
    }
    catch (const json::out_of_range&)
    {
        return Core::Unexpected(Failure{ErrorCode::PointerNotFound, parsed.path + " is not in the view"});
    }
    catch (const json::other_error&)
    {
        const auto now = Follow(before, parsed.root.rest);
        return Core::Unexpected(Failure{ErrorCode::TestFailed, parsed.path + " is " +
                                                                   (now.HasValue() ? now.Value().dump() : "not there") +
                                                                   ", not " + operation.value("value", json()).dump()});
    }
    catch (const json::parse_error& error)
    {
        if (error.id == IndexWithALeadingZero || error.id == IndexThatIsNotANumber)
        {
            return Core::Unexpected(Failure{ErrorCode::PointerNotFound, parsed.path + " is not in the view"});
        }
        return Core::Unexpected(Failure{ErrorCode::InvalidValue, error.what()});
    }
    catch (const json::exception& error)
    {
        return Core::Unexpected(Failure{ErrorCode::InvalidValue, error.what()});
    }
}

std::size_t IndexAt(const std::vector<std::string>& rest, std::size_t at)
{
    return ArrayIndex(rest.at(at)).value_or(0);
}

// The object's command, and its row in `patched` as the document will show it.
Core::Expected<Commands, Failure> ObjectCommands(const Operation& operation, json& patched)
{
    const std::uint8_t world = operation.root.world;
    const std::size_t index = IndexAt(operation.root.rest, 0);
    Commands commands;
    if (operation.op == "remove" && operation.root.rest.size() == 1)
    {
        commands.push_back(std::make_unique<Document::EraseObject>(world, index));
        return commands;
    }
    auto object = ObjectFromView(patched.at(index));
    if (!object.HasValue())
    {
        return Core::Unexpected(Failure{ErrorCode::InvalidValue, object.Error()});
    }
    patched.at(index) = ObjectView(object.Value());
    if (operation.op == "add")
    {
        commands.push_back(std::make_unique<Document::InsertObject>(world, index, object.Value()));
    }
    else
    {
        commands.push_back(std::make_unique<Document::SetObject>(world, index, object.Value()));
    }
    return commands;
}

Core::Expected<Commands, Failure> SpawnCommands(const Document::DocumentState& state, const Operation& operation,
                                                json& patched)
{
    const std::size_t section = IndexAt(operation.root.rest, 0);
    const std::size_t index = IndexAt(operation.root.rest, 2);
    Commands commands;
    if (operation.op == "remove" && operation.root.rest.size() == 3)
    {
        commands.push_back(std::make_unique<Document::EraseSpawn>(section, index));
        return commands;
    }
    const int arrangement = state.spawns.Sections().at(section).arrangement;
    json& row = patched.at(section).at("spawns").at(index);
    auto spawn = SpawnFromView(row, arrangement);
    if (!spawn.HasValue())
    {
        return Core::Unexpected(Failure{ErrorCode::InvalidValue, spawn.Error()});
    }
    row = SpawnView(spawn.Value(), arrangement);
    if (operation.op == "add")
    {
        commands.push_back(std::make_unique<Document::InsertSpawn>(section, index, spawn.Value()));
    }
    else
    {
        commands.push_back(std::make_unique<Document::SetSpawn>(section, index, spawn.Value()));
    }
    return commands;
}

// One SetGate for each number whose sides the operation changed; a gate with neither side is gone.
Core::Expected<Commands, Failure> GateCommands(const json& before, json& patched)
{
    std::set<std::string> keys;
    for (const json* view : std::array<const json*, 2>{&before, &patched})
    {
        for (const auto& [key, value] : view->items())
        {
            keys.insert(key);
        }
    }
    Commands commands;
    for (const std::string& key : keys)
    {
        const json none{{"server", nullptr}, {"client", nullptr}};
        const json& after = patched.contains(key) ? patched[key] : none;
        if (before.value(key, none) == after)
        {
            continue;
        }
        const std::optional<std::size_t> number = ArrayIndex(key);
        if (!number || *number >= Tables::GateCount)
        {
            return Core::Unexpected(Failure{ErrorCode::InvalidValue,
                                            "a gate's number goes from 0 to " + std::to_string(Tables::GateCount - 1)});
        }
        auto sides = GateFromView(after, static_cast<int>(*number));
        if (!sides.HasValue())
        {
            return Core::Unexpected(Failure{ErrorCode::InvalidValue, sides.Error()});
        }
        if (sides.Value().client == Tables::GateRecord{})
        {
            return Core::Unexpected(
                Failure{ErrorCode::InvalidValue, "a client side of nine zeros is no gate: replace it with null"});
        }
        if (sides.Value().server || sides.Value().client)
        {
            patched[key] = GateView(sides.Value());
        }
        else
        {
            patched.erase(key);
        }
        commands.push_back(std::make_unique<Document::SetGate>(static_cast<int>(*number), std::move(sides).Value()));
    }
    return commands;
}

Core::Expected<Commands, Failure> CommandsOf(const Document::DocumentState& state, const Operation& operation,
                                             const json& before, json& patched)
{
    switch (operation.root.kind)
    {
    case RootKind::Objects:
        return ObjectCommands(operation, patched);
    case RootKind::Spawns:
        return SpawnCommands(state, operation, patched);
    case RootKind::Gates:
        break;
    }
    return GateCommands(before, patched);
}

Core::Expected<Operation, PatchError> OperationOf(const Document::DocumentState& state, const json& operation,
                                                  const std::string& at)
{
    if (!operation.is_object())
    {
        return Core::Unexpected(PatchError{ErrorCode::InvalidValue, "an operation is an object", at});
    }
    const auto op = operation.find("op");
    if (op == operation.end() || !op->is_string() ||
        std::ranges::find(Operations, op->get<std::string>()) == Operations.end())
    {
        return Core::Unexpected(
            PatchError{ErrorCode::InvalidValue, "\"op\" is test, replace, add or remove", at + "/op"});
    }
    const auto path = operation.find("path");
    if (path == operation.end() || !path->is_string())
    {
        return Core::Unexpected(PatchError{ErrorCode::InvalidValue, "\"path\" is missing", at});
    }
    auto root = RootOf(state, path->get<std::string>());
    if (!root.HasValue())
    {
        return Core::Unexpected(
            PatchError{root.Error().code, path->get<std::string>() + ": " + root.Error().message, at});
    }
    Operation parsed{op->get<std::string>(), path->get<std::string>(), std::move(root).Value()};
    ResolveAppend(state, parsed);
    return parsed;
}

json ValueAt(const json& root, std::span<const std::string> tokens)
{
    auto value = Follow(root, tokens);
    return value.HasValue() ? std::move(value).Value() : json();
}

// The change the operation made, from the view before and after: null where there is none.
PatchChange ChangeOf(const Operation& operation, const json& before, const json& after)
{
    const std::span<const std::string> rest(operation.root.rest);
    const bool inserted =
        operation.op == "add" && !rest.empty() && ValueAt(before, rest.first(rest.size() - 1)).is_array();
    return {operation.op, operation.path, inserted ? json() : ValueAt(before, rest),
            operation.op == "remove" ? json() : ValueAt(after, rest)};
}

void UndoAll(Document::Document& document, std::size_t executed)
{
    for (; executed > 0; --executed)
    {
        document.Undo();
    }
}

// Runs one operation; returns the change, or std::nullopt for a test or one that changes nothing.
Core::Expected<std::optional<PatchChange>, Failure> RunOperation(Document::Document& document, const json& operation,
                                                                 const Operation& parsed, std::size_t& executed)
{
    if (std::optional<Failure> refused = RefusedDepth(parsed))
    {
        return Core::Unexpected(std::move(*refused));
    }
    const json before = RootView(document.State(), parsed.root);
    auto patched = Patched(before, operation, parsed);
    if (!patched.HasValue())
    {
        return Core::Unexpected(patched.Error());
    }
    json expected = std::move(patched).Value();
    if (parsed.op == "test" || expected == before)
    {
        return std::optional<PatchChange>();
    }
    auto commands = CommandsOf(document.State(), parsed, before, expected);
    if (!commands.HasValue())
    {
        return Core::Unexpected(commands.Error());
    }
    if (expected == before)
    {
        return std::optional<PatchChange>();
    }
    for (std::unique_ptr<Document::Command>& command : commands.Value())
    {
        document.Execute(std::move(command));
        ++executed;
    }
    if (RootView(document.State(), parsed.root) != expected)
    {
        return Core::Unexpected(Failure{ErrorCode::InternalError, "the document does not show what the patch asked"});
    }
    return std::optional<PatchChange>(ChangeOf(parsed, before, expected));
}
} // namespace

Core::Expected<std::vector<PatchChange>, PatchError> ApplyPatch(Document::Document& document, const json& patch)
{
    if (!patch.is_array())
    {
        return Core::Unexpected(PatchError{ErrorCode::InvalidValue, "a patch is an array of operations", ""});
    }
    std::vector<PatchChange> changes;
    std::size_t executed = 0;
    for (std::size_t index = 0; index < patch.size(); ++index)
    {
        const std::string at = "/" + std::to_string(index);
        auto parsed = OperationOf(document.State(), patch[index], at);
        if (!parsed.HasValue())
        {
            UndoAll(document, executed);
            return Core::Unexpected(parsed.Error());
        }
        const Operation& operation = parsed.Value();
        auto ran = RunOperation(document, patch[index], operation, executed);
        if (!ran.HasValue())
        {
            UndoAll(document, executed);
            return Core::Unexpected(PatchError{ran.Error().code,
                                               "operation " + std::to_string(index) + " (" + operation.op + " " +
                                                   operation.path + "): " + ran.Error().message,
                                               at});
        }
        if (ran.Value())
        {
            changes.push_back(std::move(*ran.Value()));
        }
    }
    return changes;
}
} // namespace Client::Cli
