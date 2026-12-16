#include "test_framework.h"

#include <QApplication>
#include <QtGlobal>

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("DITTO_PLATFORM", "headless");
    QApplication app(argc, argv);

    int passed = 0;
    int failedTests = 0;
    for (const auto& test : ditto::test::registry()) {
        const int before = ditto::test::failureCount();
        std::cout << "[ RUN ] " << test.name << "\n";
        try {
            test.fn();
        } catch (const std::exception& e) {
            ditto::test::reportFailure(__FILE__, __LINE__,
                                       std::string("uncaught exception: ") + e.what());
        }
        if (ditto::test::failureCount() == before) {
            ++passed;
            std::cout << "[  OK ] " << test.name << "\n";
        } else {
            ++failedTests;
            std::cout << "[FAILED] " << test.name << "\n";
        }
    }
    std::cout << "\n" << passed << " passed, " << failedTests << " failed, "
              << ditto::test::failureCount() << " assertion failures\n";
    return failedTests == 0 ? 0 : 1;
}
