#include "Cli/Describe.h"
#include "Cli/Run.h"

#include "support/GoldenDir.h"
#include "support/ServerDataDir.h"
#include "support/TemporaryFolder.h"

#include <nlohmann/json.hpp>
#include <nlohmann/json_fwd.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The recipes of .claude/skills/muret-world/SKILL.md, run in-process (Task 9 of
// docs/superpowers/plans/2026-11-28-world-editor-stage-3.md): each line is split as a shell splits words, $DATA,
// $SERVER and $TMP are replaced, and its exit code is its "# exit N" or 0.
namespace
{
using Client::Tests::TemporaryFolder;
using nlohmann::json;

struct Step
{
    std::string line;
    std::vector<std::string> words;
    std::optional<std::string> heredoc;
    std::string input;
    int exit = 0;
};

struct Recipe
{
    std::string name;
    std::vector<Step> steps;
};

std::string SkillText()
{
    std::ifstream file(std::filesystem::path(MU_CLIENT_SKILL_FILE), std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::vector<std::string> Lines(const std::string& text)
{
    std::vector<std::string> lines;
    std::istringstream stream(text);
    for (std::string line; std::getline(stream, line);)
    {
        if (!line.empty() && line.back() == '\r')
        {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }
    return lines;
}

bool IsNameCharacter(char c)
{
    return std::isupper(static_cast<unsigned char>(c)) != 0 || c == '_';
}

// A shell's words: quotes, backslashes, $NAME, a comment and a <<'DELIMITER' heredoc.
Step Split(const std::string& line, const std::map<std::string, std::string>& variables)
{
    Step step;
    step.line = line;
    std::string word;
    bool inWord = false;
    const auto expand = [&](std::size_t& at)
    {
        std::size_t end = at + 1;
        while (end < line.size() && IsNameCharacter(line[end]))
        {
            ++end;
        }
        const std::string name = line.substr(at + 1, end - at - 1);
        const auto variable = variables.find(name);
        if (variable == variables.end())
        {
            ADD_FAILURE() << "no $" << name << " in: " << line;
        }
        else
        {
            word += variable->second;
        }
        at = end - 1;
    };
    for (std::size_t at = 0; at < line.size(); ++at)
    {
        const char c = line[at];
        if (c == '\'')
        {
            const std::size_t end = line.find('\'', at + 1);
            word += line.substr(at + 1, end - at - 1);
            at = end;
            inWord = true;
        }
        else if (c == '"')
        {
            for (++at; at < line.size() && line[at] != '"'; ++at)
            {
                if (line[at] == '$')
                {
                    expand(at);
                }
                else
                {
                    word += line[at] == '\\' ? line[++at] : line[at];
                }
            }
            inWord = true;
        }
        else if (c == '\\')
        {
            word += line[++at];
            inWord = true;
        }
        else if (c == '$')
        {
            expand(at);
            inWord = true;
        }
        else if (c == '<' && !inWord && line.compare(at, 2, "<<") == 0)
        {
            std::string delimiter = line.substr(at + 2);
            delimiter = delimiter.substr(0, delimiter.find_first_of(" \t"));
            std::erase(delimiter, '\'');
            step.heredoc = delimiter;
            at += 2 + delimiter.size() + 1;
        }
        else if (c == '#' && !inWord)
        {
            std::istringstream comment(line.substr(at + 1));
            std::string keyword;
            if (comment >> keyword && keyword == "exit")
            {
                comment >> step.exit;
            }
            break;
        }
        else if (c == ' ' || c == '\t')
        {
            if (inWord)
            {
                step.words.push_back(std::move(word));
                word.clear();
                inWord = false;
            }
        }
        else
        {
            word += c;
            inWord = true;
        }
    }
    if (inWord)
    {
        step.words.push_back(std::move(word));
    }
    return step;
}

// Each <!-- recipe: <name> --> and the bash block below it.
std::vector<Recipe> ReadRecipes(const std::string& text, const std::map<std::string, std::string>& variables)
{
    constexpr std::string_view Opening = "<!-- recipe: ";
    std::vector<Recipe> recipes;
    const std::vector<std::string> lines = Lines(text);
    for (std::size_t at = 0; at < lines.size(); ++at)
    {
        if (!lines[at].starts_with(Opening))
        {
            continue;
        }
        Recipe recipe;
        recipe.name = lines[at].substr(Opening.size(), lines[at].find(" -->") - Opening.size());
        for (at += 2; at < lines.size() && lines[at] != "```"; ++at)
        {
            if (lines[at].empty())
            {
                continue;
            }
            Step step = Split(lines[at], variables);
            if (step.heredoc)
            {
                for (++at; at < lines.size() && lines[at] != *step.heredoc; ++at)
                {
                    step.input += lines[at] + "\n";
                }
            }
            recipe.steps.push_back(std::move(step));
        }
        recipes.push_back(std::move(recipe));
    }
    return recipes;
}

std::vector<std::string> RecipeNames()
{
    std::vector<std::string> names;
    for (const Recipe& recipe : ReadRecipes(SkillText(), {{"DATA", ""}, {"SERVER", ""}, {"TMP", ""}}))
    {
        names.push_back(recipe.name);
    }
    return names;
}

class MuWorldRecipes : public ::testing::TestWithParam<std::string>
{
};

TEST_F(MuWorldRecipes, TheSkillHasRecipes)
{
    const std::vector<std::string> names = RecipeNames();

    const std::set<std::string> listed(names.begin(), names.end());
    EXPECT_EQ(listed.size(), names.size());
    for (const std::string name :
         {"create-and-inspect", "move-an-npc", "add-a-monster-area", "add-a-gate", "check-and-export", "roundtrip"})
    {
        EXPECT_TRUE(listed.contains(name)) << name;
    }
}

TEST_F(MuWorldRecipes, TheBriefMatchesTheSkill)
{
    const std::vector<std::string> lines = Lines(SkillText());
    const auto title = std::ranges::find_if(lines, [](const std::string& line) { return line.starts_with("# "); });
    ASSERT_NE(title, lines.end());
    std::string paragraph;
    for (auto line = std::next(title, 2); line != lines.end() && !line->empty(); ++line)
    {
        paragraph += (paragraph.empty() ? "" : " ") + *line;
    }

    EXPECT_EQ(paragraph, Client::Cli::Brief());
}

TEST_P(MuWorldRecipes, EveryRecipeRuns)
{
    TemporaryFolder temporary{"recipe"};
    const std::map<std::string, std::string> variables{
        {"DATA", Client::Tests::RepoDataDir().generic_string()},
        {"SERVER", Client::Tests::RepoServerDataDir().generic_string()},
        {"TMP", temporary.Path().generic_string()},
    };
    const std::vector<Recipe> recipes = ReadRecipes(SkillText(), variables);
    const auto recipe = std::ranges::find(recipes, GetParam(), &Recipe::name);
    ASSERT_NE(recipe, recipes.end());
    ASSERT_FALSE(recipe->steps.empty());

    for (const Step& step : recipe->steps)
    {
        ASSERT_FALSE(step.words.empty()) << step.line;
        ASSERT_EQ(step.words.front(), "muworld") << step.line;
        std::istringstream in(step.input);
        std::ostringstream out;
        std::ostringstream err;
        const std::vector<std::string> arguments(step.words.begin() + 1, step.words.end());

        const int exit = Client::Cli::Run(arguments, in, out, err);

        ASSERT_EQ(exit, step.exit) << step.line << "\n" << out.str() << err.str();
        const json envelope = json::parse(exit <= 1 ? out.str() : err.str(), nullptr, false);
        ASSERT_FALSE(envelope.is_discarded()) << step.line;
        EXPECT_EQ(envelope["ok"], exit <= 1) << step.line;
        EXPECT_EQ(envelope["schema"], 1) << step.line;
    }
}

std::string TestNameOf(const ::testing::TestParamInfo<std::string>& info)
{
    std::string name = info.param;
    std::ranges::replace(name, '-', '_');
    return name;
}

INSTANTIATE_TEST_SUITE_P(Skill, MuWorldRecipes, ::testing::ValuesIn(RecipeNames()), TestNameOf);
} // namespace
