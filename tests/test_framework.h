#pragma once

#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace ditto::test {

struct TestCase {
    const char* name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

inline int& failureCount() {
    static int failures = 0;
    return failures;
}

struct Registrar {
    Registrar(const char* name, void (*fn)()) {
        registry().push_back(TestCase{name, fn});
    }
};

struct TestFailure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline void reportFailure(const char* file, int line, const std::string& message) {
    ++failureCount();
    std::cerr << "  FAIL " << file << ":" << line << ": " << message << "\n";
}

inline std::filesystem::path uniqueTempDir(const std::string& prefix) {
    static int counter = 0;
    auto stamp = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    auto path = std::filesystem::temp_directory_path() /
                (prefix + "-" + std::to_string(stamp) + "-" + std::to_string(++counter));
    std::filesystem::create_directories(path);
    return path;
}

template <typename A, typename B>
void checkEq(const char* file, int line, const A& a, const B& b, const char* exprA, const char* exprB) {
    if (!(a == b)) {
        std::ostringstream ss;
        ss << exprA << " == " << exprB << " (" << a << " vs " << b << ")";
        reportFailure(file, line, ss.str());
    }
}

inline void checkThrows(const char* file, int line, const std::function<void()>& fn) {
    try {
        fn();
        reportFailure(file, line, "expected an exception but none was thrown");
    } catch (const std::exception&) {
        // expected
    } catch (...) {
        // expected (some third-party libraries throw non-std exceptions)
    }
}

} // namespace ditto::test

#define TEST_CASE(name)                                                              \
    static void test_##name();                                                       \
    static ::ditto::test::Registrar registrar_##name(#name, &test_##name);           \
    static void test_##name()

#define CHECK(condition)                                                             \
    do {                                                                             \
        if (!(condition)) {                                                          \
            ::ditto::test::reportFailure(__FILE__, __LINE__, #condition);            \
        }                                                                            \
    } while (0)

#define REQUIRE(condition)                                                           \
    do {                                                                             \
        if (!(condition)) {                                                          \
            throw ::ditto::test::TestFailure(std::string("REQUIRE failed: ") + #condition); \
        }                                                                            \
    } while (0)

#define CHECK_EQ(a, b) ::ditto::test::checkEq(__FILE__, __LINE__, (a), (b), #a, #b)
#define CHECK_THROWS(expr)                                                           \
    ::ditto::test::checkThrows(__FILE__, __LINE__, [&]() { (void)(expr); })
