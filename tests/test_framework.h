#pragma once

#include <iostream>
#include <string>
#include <vector>

struct TestCase {
    std::string name;
    bool passed;
    std::string expected;
    std::string actual;
};

class TestRunner {
public:
    void check(const std::string& name,
               bool condition,
               const std::string& expected,
               const std::string& actual) {
        results_.push_back({name, condition, expected, actual});
        if (condition) {
            ++passed_;
            std::cout << "[PASS] " << name << "\n";
        } else {
            ++failed_;
            std::cout << "[FAIL] " << name
                      << "\n       expected: " << expected
                      << "\n       actual:   " << actual << "\n";
        }
    }

    void checkEq(const std::string& name,
                 const std::string& expected,
                 const std::string& actual) {
        check(name, expected == actual, expected, actual);
    }

    void checkEqInt(const std::string& name, long long expected, long long actual) {
        check(name, expected == actual, std::to_string(expected), std::to_string(actual));
    }

    void checkTrue(const std::string& name, bool actual) {
        check(name, actual, "true", actual ? "true" : "false");
    }

    void checkFalse(const std::string& name, bool actual) {
        check(name, !actual, "false", actual ? "true" : "false");
    }

    int finish(const std::string& title) const {
        std::cout << "\n" << title << ": passed " << passed_
                  << ", failed " << failed_ << ", total " << results_.size() << "\n";
        return failed_ == 0 ? 0 : 1;
    }

private:
    std::vector<TestCase> results_;
    int passed_ = 0;
    int failed_ = 0;
};
