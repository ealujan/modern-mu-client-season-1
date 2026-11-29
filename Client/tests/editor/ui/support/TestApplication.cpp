#include "editor/ui/support/TestApplication.h"

#include <QApplication>
#include <QProcessEnvironment>
#include <QString>
#include <gtest/gtest.h>

#include <array>
#include <memory>

namespace Client::Tests
{
namespace
{
class ApplicationEnvironment final : public testing::Environment
{
public:
    QApplication& Application()
    {
        if (!m_application)
        {
            static char executable[] = "editor-ui-test";
            static char platformOption[] = "-platform";
            static char offscreen[] = "offscreen";
            const bool defaultPlatform =
                !QProcessEnvironment::systemEnvironment().contains(QStringLiteral("QT_QPA_PLATFORM"));
            m_argc = defaultPlatform ? DefaultArgumentCount : 1;
            m_argv = defaultPlatform ? Arguments{executable, platformOption, offscreen, nullptr}
                                     : Arguments{executable, nullptr};
            m_application = std::make_unique<QApplication>(m_argc, m_argv.data());
        }
        return *m_application;
    }

    void TearDown() override
    {
        // Qt 6.4 can crash during static destruction after QTest sends mouse events.
        m_application.reset();
    }

private:
    static constexpr int DefaultArgumentCount = 3;
    using Arguments = std::array<char*, DefaultArgumentCount + 1>;

    int m_argc = 0;
    Arguments m_argv{};
    std::unique_ptr<QApplication> m_application;
};

auto* const RegisteredEnvironment = []
{
    auto* environment = new ApplicationEnvironment;
    testing::AddGlobalTestEnvironment(environment);
    return environment;
}();
} // namespace

QApplication& TestApplication()
{
    return RegisteredEnvironment->Application();
}
} // namespace Client::Tests
