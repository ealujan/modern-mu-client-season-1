#include "Checks/FileChecks.h"

#include "Checks/Finding.h"
#include "Checks/FindingCodes.h"
#include "Document/DocumentFile.h"
#include "Document/DocumentState.h"
#include "ServerData/GateFile.h"
#include "ServerData/MonsterSetBaseFile.h"

#include <cstddef>
#include <string>
#include <vector>

namespace Client::Checks
{
namespace
{
bool SpawnsComeBack(const ServerData::MonsterSetBaseFile& spawns)
{
    const std::vector<std::byte> written = spawns.Write();
    const auto read = ServerData::MonsterSetBaseFile::Read(written);
    return read.HasValue() && read.Value().Sections() == spawns.Sections();
}

bool GatesComeBack(const ServerData::GateFile& gates)
{
    const std::vector<std::byte> written = gates.Write();
    const auto read = ServerData::GateFile::Read(written);
    return read.HasValue() && read.Value().Gates() == gates.Gates();
}

void Add(Document::FileKind kind, std::vector<Finding>& findings)
{
    const std::string name = Document::OriginalName({kind, 0});
    findings.push_back({Codes::FileNotWrittenAsRead, Severity::Error, FilePlace{{kind, 0}},
                        name + " gives other rows when the GameServer reads it back (a number above 2^24 is rounded "
                               "through a float)",
                        name});
}
} // namespace

void CheckFiles(const Document::DocumentState& state, std::vector<Finding>& findings)
{
    if (!SpawnsComeBack(state.spawns))
    {
        Add(Document::FileKind::Spawns, findings);
    }
    if (!GatesComeBack(state.serverGates))
    {
        Add(Document::FileKind::ServerGates, findings);
    }
}
} // namespace Client::Checks
