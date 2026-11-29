#pragma once

#include "Cli/ErrorCode.h"
#include "Core/Expected.h"
#include "Document/Document.h"

#include <nlohmann/json.hpp> // IWYU pragma: keep
#include <nlohmann/json_fwd.hpp>

#include <string>
#include <vector>

// muworld apply: a JSON Patch (RFC 6902) of test, replace, add and remove over the view's objects, spawns and gates,
// as the document's commands (Task 8 of docs/superpowers/plans/2026-11-28-world-editor-stage-3.md).
namespace Client::Cli
{
// The view's values at the pointer before and after, null where there is none.
struct PatchChange
{
    std::string op;
    std::string pointer;
    nlohmann::json before;
    nlohmann::json after;
};

// `pointer` points into the patch: /<k> for its operation k, /<k>/op for an operation it does not take.
struct PatchError
{
    ErrorCode code = ErrorCode::InvalidValue;
    std::string message;
    std::string pointer;
};

// All or nothing: on an error every command the patch ran is undone. A test and a replace that changes nothing are
// not listed.
Core::Expected<std::vector<PatchChange>, PatchError> ApplyPatch(Document::Document& document,
                                                                const nlohmann::json& patch);
} // namespace Client::Cli
