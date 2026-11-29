#pragma once

#include "Project/ProjectManifest.h"
#include "Session/EditorSession.h"
#include "Session/ToolInput.h"
#include "editor/support/CopyOrigins.h"
#include "editor/ui/support/TestApplication.h"
#include "support/TemporaryFolder.h"

#include <gtest/gtest.h>

#include <optional>
#include <utility>

namespace Client::Tests
{
class DockTestProject : public ::testing::Test
{
protected:
    void SetUp() override
    {
        TestApplication();
        const Project::Origins origins = CopyOrigins(m_folder.Path() / "originals");
        auto created = Session::EditorSession::Create(m_folder.Path() / "project", origins);
        ASSERT_TRUE(created.HasValue());
        session.emplace(std::move(created).Value());
        input.emplace(*session);
    }

    std::optional<Session::EditorSession> session;
    std::optional<Session::ToolInput> input;

private:
    TemporaryFolder m_folder{"editor-docks"};
};
} // namespace Client::Tests
