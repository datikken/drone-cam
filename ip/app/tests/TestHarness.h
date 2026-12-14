#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/*
 * Minimal, dependency-free test harness. Tests are registered as named
 * lambdas and run sequentially; the first assertion failure throws and the
 * runner records it, then continues with the next test.
 */
class TestRegistry {
public:
    void add(const std::string &name, const std::function<void()> &fn)
    {
        tests_.push_back({ name, fn });
    }

    int run()
    {
        int failed = 0;
        for (const auto &t : tests_) {
            try {
                t.fn();
                std::cout << "[PASS] " << t.name << "\n";
            } catch (const std::exception &e) {
                ++failed;
                std::cout << "[FAIL] " << t.name << "\n       " << e.what() << "\n";
            }
        }

        const int passed = static_cast<int>(tests_.size()) - failed;
        std::cout << "\n" << passed << " / " << tests_.size() << " tests passed\n";
        return failed == 0 ? 0 : 1;
    }

private:
    struct Entry {
        std::string name;
        std::function<void()> fn;
    };
    std::vector<Entry> tests_;
};

#define TEST_FAIL(msg) \
    throw std::runtime_error(std::string(msg) + " (" + __FILE__ + ":" + \
                             std::to_string(__LINE__) + ")")

#define ASSERT_TRUE(cond) \
    do { if (!(cond)) TEST_FAIL("ASSERT_TRUE(" #cond ")"); } while (0)

#define ASSERT_FALSE(cond) \
    do { if (cond) TEST_FAIL("ASSERT_FALSE(" #cond ")"); } while (0)

#define ASSERT_EQ(a, b) \
    do { \
        auto va_ = (a); \
        auto vb_ = (b); \
        if (!(va_ == vb_)) { \
            std::ostringstream os_; \
            os_ << "ASSERT_EQ(" #a ", " #b "): " << va_ << " != " << vb_; \
            TEST_FAIL(os_.str()); \
        } \
    } while (0)

#define ASSERT_CONTAINS(haystack, needle) \
    do { \
        const std::string h_ = (haystack); \
        const std::string n_ = (needle); \
        if (h_.find(n_) == std::string::npos) { \
            std::ostringstream os_; \
            os_ << "ASSERT_CONTAINS: \"" << n_ << "\" not found in \"" << h_ << "\""; \
            TEST_FAIL(os_.str()); \
        } \
    } while (0)
