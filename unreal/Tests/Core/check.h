#pragma once
// A very small test runner. TEST(name) { CHECK(...); } in any file under Tests/Core; Scripts/test_core.sh builds and runs them.
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

struct Test { const char* name; void (*run)(); };
std::vector<Test>& tests();
extern int failures;

struct Register { Register(const char* name, void (*run)()) { tests().push_back({name, run}); } };

#define TEST(name) static void name(); static Register register_##name(#name, name); static void name()
#define CHECK(what) do { if (!(what)) { ++failures; std::printf("  %s:%d: %s\n", __FILE__, __LINE__, #what); } } while (0)
#define CHECK_NEAR(a, b, by) do { const double a_ = (a), b_ = (b); if (!(std::abs(a_ - b_) <= (by))) { ++failures; \
	std::printf("  %s:%d: %s is %g, not %g\n", __FILE__, __LINE__, #a, a_, b_); } } while (0)
