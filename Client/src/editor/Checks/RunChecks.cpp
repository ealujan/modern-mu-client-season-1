#include "Checks/RunChecks.h"

#include "Checks/CellChecks.h"
#include "Checks/FileChecks.h"
#include "Checks/Finding.h"
#include "Checks/GateChecks.h"
#include "Checks/ObjectChecks.h"
#include "Checks/SpawnChecks.h"
#include "Document/DocumentState.h"

#include <cstddef>
#include <map>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace Client::Checks
{
std::vector<Finding> RunChecks(const Document::DocumentState& state)
{
    std::vector<Finding> findings;
    CheckObjects(state, findings);
    CheckSpawns(state, findings);
    CheckGates(state, findings);
    CheckCells(state, findings);
    CheckFiles(state, findings);
    return findings;
}

std::vector<bool> NewMarks(std::span<const Finding> current, std::span<const Finding> original)
{
    std::map<std::pair<std::string_view, std::string_view>, std::size_t> originals;
    for (const Finding& finding : original)
    {
        ++originals[{finding.code, finding.identity}];
    }
    std::vector<bool> marks;
    marks.reserve(current.size());
    for (const Finding& finding : current)
    {
        const auto old = originals.find({finding.code, finding.identity});
        const bool isNew = old == originals.end() || old->second == 0;
        if (!isNew)
        {
            --old->second;
        }
        marks.push_back(isNew);
    }
    return marks;
}

std::vector<Finding> NewFindings(std::span<const Finding> current, std::span<const Finding> original)
{
    const std::vector<bool> marks = NewMarks(current, original);
    std::vector<Finding> added;
    for (std::size_t index = 0; index < current.size(); ++index)
    {
        if (marks[index])
        {
            added.push_back(current[index]);
        }
    }
    return added;
}
} // namespace Client::Checks
