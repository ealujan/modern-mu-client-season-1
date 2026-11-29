#include "Cli/Run.h"

#include "Cli/ErrorCode.h"
#include "Project/ProjectManifest.h"
#include "editor/support/CopyOrigins.h"
#include "support/TemporaryFolder.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
using Client::Cli::ErrorCode;
using Client::Cli::ErrorCodeName;
using Client::Cli::ExitCodeOf;
using Client::Cli::Run;
using Client::Project::Origins;
using Client::Tests::CopyOrigins;
using Client::Tests::TemporaryFolder;
using nlohmann::json;

struct Outcome
{
    int exit = 0;
    std::string out;
    std::string err;

    [[nodiscard]] json Out() const
    {
        return json::parse(out);
    }

    [[nodiscard]] json Err() const
    {
        return json::parse(err);
    }
};

Outcome Execute(const std::vector<std::string>& arguments, const std::string& input = {})
{
    std::istringstream in(input);
    std::ostringstream out;
    std::ostringstream err;
    const int exit = Run(arguments, in, out, err);
    return {exit, out.str(), err.str()};
}

std::string Text(const std::filesystem::path& path)
{
    return path.generic_string();
}

class MuWorldTest : public ::testing::Test
{
protected:
    Outcome Create()
    {
        return Execute({"project", "create", "--data", Text(origins.clientData), "--server", Text(origins.serverData),
                        Text(project)});
    }

    TemporaryFolder temporary{"muworld"};
    Origins origins = CopyOrigins(temporary.Path() / "originals");
    std::filesystem::path project = temporary.Path() / "project";
};

TEST_F(MuWorldTest, TheDescriptionListsEveryCommand)
{
    const Outcome alone = Execute({});
    const Outcome help = Execute({"--help"});

    ASSERT_EQ(alone.exit, 0) << alone.err;
    const json description = alone.Out()["data"];
    std::set<std::string> names;
    for (const json& command : description["commands"])
    {
        names.insert(command["name"].get<std::string>());
    }
    EXPECT_EQ(names, (std::set<std::string>{"apply", "check", "export", "get", "info", "project create", "roundtrip"}));
    EXPECT_EQ(help.Out()["data"], description);
    EXPECT_EQ(description["error_codes"].size(), 13U);
}

TEST_F(MuWorldTest, ACommandsHelpIsItsEntry)
{
    const Outcome help = Execute({"get", "--help"});

    ASSERT_EQ(help.exit, 0) << help.err;
    const json entry = help.Out()["data"];
    EXPECT_EQ(entry["name"], "get");
    std::set<std::string> parameters;
    for (const json& parameter : entry["parameters"])
    {
        parameters.insert(parameter["name"].get<std::string>());
    }
    EXPECT_EQ(parameters, (std::set<std::string>{"project", "pointer", "--limit", "--offset"}));
    EXPECT_FALSE(entry["examples"].empty());
}

TEST_F(MuWorldTest, AFlagIsABoolean)
{
    const Outcome help = Execute({"check", "--help"});

    ASSERT_EQ(help.exit, 0) << help.err;
    const json parameters = help.Out()["data"]["parameters"];
    const auto all =
        std::ranges::find_if(parameters, [](const json& parameter) { return parameter["name"] == "--all"; });
    ASSERT_NE(all, parameters.end());
    EXPECT_EQ((*all)["type"], "boolean");
}

TEST_F(MuWorldTest, VersionIsJson)
{
    const Outcome version = Execute({"--version"});

    ASSERT_EQ(version.exit, 0);
    EXPECT_EQ(version.Out()["data"], (json{{"version", "0.1.0"}}));
}

TEST_F(MuWorldTest, CreateThenInfo)
{
    const Outcome created = Create();
    ASSERT_EQ(created.exit, 0) << created.err;
    EXPECT_EQ(created.Out()["command"], "project create");
    EXPECT_EQ(created.Out()["data"]["dry_run"], false);

    const Outcome info = Execute({"info", Text(project)});

    ASSERT_EQ(info.exit, 0) << info.err;
    const json data = info.Out()["data"];
    EXPECT_TRUE(data["files"].empty());
    EXPECT_EQ(data["worlds"].size(), 18U);
    EXPECT_EQ(data["worlds"][0]["world"], 1);
    EXPECT_EQ(data["worlds"][0]["objects"], 2870);
    EXPECT_EQ(data["worlds"][1]["missing"].size(), 5U);
}

TEST_F(MuWorldTest, ADryRunCreatesNothing)
{
    const Outcome created = Execute({"project", "create", "--data", Text(origins.clientData), "--server",
                                     Text(origins.serverData), Text(project), "--dry-run"});

    ASSERT_EQ(created.exit, 0) << created.err;
    EXPECT_EQ(created.Out()["data"]["dry_run"], true);
    EXPECT_FALSE(std::filesystem::exists(project));
}

TEST_F(MuWorldTest, CreateIntoAFolderThatIsNotEmptyIsNotEmpty)
{
    std::filesystem::create_directories(project);
    std::ofstream(project / "notes.txt") << "mine";
    const std::vector<std::string> arguments{
        "project", "create", "--data", Text(origins.clientData), "--server", Text(origins.serverData), Text(project)};

    const Outcome created = Execute(arguments);

    EXPECT_EQ(created.exit, 30);
    EXPECT_TRUE(created.out.empty());
    const json error = created.Err();
    EXPECT_EQ(error["ok"], false);
    EXPECT_EQ(error["schema"], 1);
    EXPECT_EQ(error["error"]["code"], "NOT_EMPTY");
    EXPECT_EQ(error["error"]["input"], (json{{"command", "project create"}, {"arguments", arguments}}));
}

TEST_F(MuWorldTest, InfoOnAFolderWithoutAManifestIsNotAProject)
{
    std::filesystem::create_directories(project);

    const Outcome info = Execute({"info", Text(project)});

    EXPECT_EQ(info.exit, 20);
    EXPECT_EQ(info.Err()["error"]["code"], "NOT_A_PROJECT");
}

TEST_F(MuWorldTest, AnUnknownCommandIsUsage)
{
    const Outcome unknown = Execute({"paint", Text(project)});

    EXPECT_EQ(unknown.exit, 2);
    EXPECT_EQ(unknown.Err()["error"]["code"], "USAGE");
}

TEST_F(MuWorldTest, GetPagesAnArray)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome got = Execute({"get", Text(project), "/worlds/1/objects", "--limit", "1", "--offset", "1"});

    ASSERT_EQ(got.exit, 0) << got.err;
    const json data = got.Out()["data"];
    EXPECT_EQ(data["pointer"], "/worlds/1/objects");
    EXPECT_EQ(data["value"].size(), 1U);
    EXPECT_EQ(data["total"], 2870);
    EXPECT_EQ(data["offset"], 1);
    EXPECT_EQ(data["limit"], 1);
}

TEST_F(MuWorldTest, ALimitAboveAThousandIsInvalid)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome got = Execute({"get", Text(project), "/worlds/1/objects", "--limit", "1001"});

    EXPECT_EQ(got.exit, 2);
    EXPECT_EQ(got.Err()["error"]["code"], "INVALID_VALUE");
}

TEST_F(MuWorldTest, GetACell)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome got = Execute({"get", Text(project), "/worlds/1/cells/135/123"});

    ASSERT_EQ(got.exit, 0) << got.err;
    const json cell = got.Out()["data"]["value"];
    EXPECT_EQ(cell["client"], 5);
    for (const char* layer : {"height", "tile1", "tile2", "alpha", "server"})
    {
        EXPECT_TRUE(cell[layer].is_number_integer()) << layer;
    }
}

TEST_F(MuWorldTest, GetAPointerThatIsNotThereIsPointerNotFound)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome got = Execute({"get", Text(project), "/worlds/1/objects/2870"});

    EXPECT_EQ(got.exit, 20);
    EXPECT_EQ(got.Err()["error"]["code"], "POINTER_NOT_FOUND");
    EXPECT_EQ(got.Err()["error"]["pointer"], "/worlds/1/objects/2870");
}

TEST_F(MuWorldTest, CheckOnAnUntouchedProjectHasNoNewFindings)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome checked = Execute({"check", Text(project)});

    ASSERT_EQ(checked.exit, 0) << checked.err;
    EXPECT_TRUE(checked.Out()["data"]["findings"].empty());
    EXPECT_EQ(checked.Out()["data"]["errors"], 0);
}

TEST_F(MuWorldTest, CheckAllMarksTheOriginals)
{
    ASSERT_EQ(Create().exit, 0);

    json findings = json::array();
    std::size_t total = 1;
    while (findings.size() < total)
    {
        const Outcome checked =
            Execute({"check", Text(project), "--all", "--limit", "1000", "--offset", std::to_string(findings.size())});
        ASSERT_EQ(checked.exit, 0) << checked.err;
        const json data = checked.Out()["data"];
        ASSERT_FALSE(data["findings"].empty());
        findings.insert(findings.end(), data["findings"].begin(), data["findings"].end());
        total = data["total"].get<std::size_t>();
    }
    const auto gate =
        std::ranges::find_if(findings, [](const json& finding) { return finding["pointer"] == "/gates/116/server"; });
    ASSERT_NE(gate, findings.end());
    EXPECT_EQ((*gate)["code"], "GATE_MAP_NOT_LOADED");
    EXPECT_EQ((*gate)["severity"], "error");
    EXPECT_EQ((*gate)["original"], true);
}

TEST_F(MuWorldTest, CheckPagesItsFindings)
{
    ASSERT_EQ(Create().exit, 0);
    const json every = Execute({"check", Text(project), "--all", "--limit", "1000"}).Out()["data"];

    const Outcome checked = Execute({"check", Text(project), "--all", "--limit", "1", "--offset", "1"});

    ASSERT_EQ(checked.exit, 0) << checked.err;
    const json data = checked.Out()["data"];
    ASSERT_GT(every["total"], 1);
    EXPECT_EQ(data["total"], every["total"]);
    EXPECT_EQ(data["offset"], 1);
    EXPECT_EQ(data["limit"], 1);
    ASSERT_EQ(data["findings"].size(), 1U);
    EXPECT_EQ(data["findings"][0], every["findings"][1]);
}

TEST_F(MuWorldTest, CheckRefusesALimitOverTheLargest)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome checked = Execute({"check", Text(project), "--limit", "1001"});

    EXPECT_EQ(checked.exit, 2);
    EXPECT_EQ(checked.Err()["error"]["code"], "INVALID_VALUE");
}

TEST_F(MuWorldTest, ExportWritesNothingWithoutChanges)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome exported = Execute({"export", Text(project), Text(temporary.Path() / "out")});

    ASSERT_EQ(exported.exit, 0) << exported.err;
    EXPECT_TRUE(exported.Out()["data"]["written"].empty());
}

TEST_F(MuWorldTest, RoundtripOfTheCopiedOriginsIsTheSame)
{
    const Outcome checked = Execute({"roundtrip", Text(origins.clientData), "--server", Text(origins.serverData)});

    ASSERT_EQ(checked.exit, 0) << checked.err;
    EXPECT_EQ(checked.Out()["data"]["same"], 13);
    EXPECT_TRUE(checked.Out()["data"]["different"].empty());
    EXPECT_TRUE(checked.Out()["data"]["unreadable"].empty());
}

constexpr std::string_view AddObject = R"([{"op": "add", "path": "/worlds/7/objects/-", "value":
    {"type": 1, "position": [1000, 2000, 0], "angle": [0, 0, 0], "scale": 1}}])";

TEST_F(MuWorldTest, ApplyReadsThePatchFromStdin)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome applied = Execute({"apply", Text(project), "-"}, std::string(AddObject));

    ASSERT_EQ(applied.exit, 0) << applied.err;
    const json data = applied.Out()["data"];
    EXPECT_EQ(data["changed"], true);
    EXPECT_EQ(data["dry_run"], false);
    ASSERT_EQ(data["changes"].size(), 1U);
    EXPECT_EQ(data["changes"][0]["op"], "add");
    EXPECT_EQ(data["changes"][0]["pointer"], "/worlds/7/objects/1489");
    EXPECT_TRUE(data["changes"][0]["old"].is_null());
    EXPECT_EQ(data["changes"][0]["new"]["type"], 1);
}

TEST_F(MuWorldTest, ApplyDryRunSavesNothing)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome applied = Execute({"apply", Text(project), "-", "--dry-run"}, std::string(AddObject));

    ASSERT_EQ(applied.exit, 0) << applied.err;
    EXPECT_EQ(applied.Out()["data"]["dry_run"], true);
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(project), std::filesystem::directory_iterator()), 1);
}

TEST_F(MuWorldTest, ApplySavesTheProject)
{
    ASSERT_EQ(Create().exit, 0);
    const std::filesystem::path patch = temporary.Path() / "patch.json";
    std::ofstream(patch) << AddObject;

    const Outcome applied = Execute({"apply", Text(project), Text(patch)});

    ASSERT_EQ(applied.exit, 0) << applied.err;
    EXPECT_TRUE(std::filesystem::exists(project / "client" / "World7" / "EncTerrain7.obj"));
}

TEST_F(MuWorldTest, AnApplyThatFailsHalfwaySavesNothing)
{
    ASSERT_EQ(Create().exit, 0);
    std::string patch(AddObject);
    patch.insert(patch.rfind(']'), R"(, {"op": "test", "path": "/worlds/7/objects/0/type", "value": -1})");

    const Outcome applied = Execute({"apply", Text(project), "-"}, patch);

    EXPECT_EQ(applied.exit, 30);
    EXPECT_EQ(applied.Err()["error"]["code"], "TEST_FAILED");
    EXPECT_EQ(applied.Err()["error"]["pointer"], "/1");
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(project), std::filesystem::directory_iterator()), 1);
}

TEST_F(MuWorldTest, ApplyOfAPatchThatIsNotJsonIsInvalidValue)
{
    ASSERT_EQ(Create().exit, 0);

    const Outcome applied = Execute({"apply", Text(project), "-"}, "[{\"op\": ");

    EXPECT_EQ(applied.exit, 2);
    EXPECT_EQ(applied.Err()["error"]["code"], "INVALID_VALUE");
}

TEST(MuWorldCodesTest, EveryErrorCodeHasItsExitCode)
{
    const std::array<std::pair<ErrorCode, std::pair<const char*, int>>, 13> table{{
        {ErrorCode::Usage, {"USAGE", 2}},
        {ErrorCode::InvalidValue, {"INVALID_VALUE", 2}},
        {ErrorCode::NotEditable, {"NOT_EDITABLE", 2}},
        {ErrorCode::FileNotFound, {"FILE_NOT_FOUND", 20}},
        {ErrorCode::PointerNotFound, {"POINTER_NOT_FOUND", 20}},
        {ErrorCode::NotAProject, {"NOT_A_PROJECT", 20}},
        {ErrorCode::CorruptFile, {"CORRUPT_FILE", 30}},
        {ErrorCode::StaleFile, {"STALE_FILE", 30}},
        {ErrorCode::TestFailed, {"TEST_FAILED", 30}},
        {ErrorCode::NotEmpty, {"NOT_EMPTY", 30}},
        {ErrorCode::ChecksFailed, {"CHECKS_FAILED", 30}},
        {ErrorCode::IoError, {"IO_ERROR", 30}},
        {ErrorCode::InternalError, {"INTERNAL_ERROR", 70}},
    }};

    for (const auto& [code, expected] : table)
    {
        EXPECT_EQ(ErrorCodeName(code), expected.first);
        EXPECT_EQ(ExitCodeOf(code), expected.second) << expected.first;
    }
}
} // namespace
