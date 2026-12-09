// Minimal dependency-free test harness.
#pragma once

#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace lbtest
{
	struct TestCase
	{
		const char *name;
		std::function<void()> body;
	};

	inline std::vector<TestCase> &registry()
	{
		static std::vector<TestCase> tests;
		return tests;
	}

	inline int &failures()
	{
		static int count = 0;
		return count;
	}

	struct Registrar
	{
		Registrar(const char *name, std::function<void()> body)
		{
			registry().push_back({ name, std::move(body) });
		}
	};

	inline int run_all()
	{
		int failedTests = 0;
		for (const auto &t : registry())
		{
			const int before = failures();
			t.body();
			const bool ok = (failures() == before);
			std::printf("[%s] %s\n", ok ? " OK " : "FAIL", t.name);
			if (!ok)
			{
				failedTests++;
			}
		}
		std::printf("\n%zu tests, %d failed\n", registry().size(), failedTests);
		return failedTests == 0 ? 0 : 1;
	}
} // namespace lbtest

#define LB_CONCAT2(a, b) a##b
#define LB_CONCAT(a, b) LB_CONCAT2(a, b)
#define TEST(name)                                                                      \
	static void LB_CONCAT(test_fn_, __LINE__)();                                        \
	static lbtest::Registrar LB_CONCAT(test_reg_, __LINE__)(name, LB_CONCAT(test_fn_, __LINE__)); \
	static void LB_CONCAT(test_fn_, __LINE__)()

#define CHECK(cond)                                                              \
	do                                                                           \
	{                                                                            \
		if (!(cond))                                                             \
		{                                                                        \
			std::printf("    %s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
			lbtest::failures()++;                                                \
		}                                                                        \
	} while (0)

#define CHECK_NEAR(a, b, tol)                                                                  \
	do                                                                                         \
	{                                                                                          \
		const double va = static_cast<double>(a);                                              \
		const double vb = static_cast<double>(b);                                              \
		if (!(std::fabs(va - vb) <= static_cast<double>(tol)))                                 \
		{                                                                                      \
			std::printf("    %s:%d: CHECK_NEAR(%s, %s) failed: %g vs %g\n", __FILE__, __LINE__, #a, #b, va, vb); \
			lbtest::failures()++;                                                              \
		}                                                                                      \
	} while (0)
