// Standalone test for gamemgr/modversion.h.
// Build from the source root:
//   c++ -std=c++17 -Igamemgr gamemgr/tests/test_modversion.cc -o /tmp/test_modversion && /tmp/test_modversion
#include "modversion.h"

#include <cstdio>

static int failures = 0;

static void check_cmp(const char* a, const char* b, int expected) {
	int        result = 99;
	const bool ok     = compare_mod_versions(a, b, result);
	if (!ok || result != expected) {
		std::printf("FAIL: compare(%s, %s) = %d (ok=%d), expected %d\n", a, b, result, ok, expected);
		failures++;
	}
}

static void check_bad(const char* text) {
	std::vector<unsigned> v;
	if (parse_mod_version(text, v)) {
		std::printf("FAIL: '%s' should not parse\n", text);
		failures++;
	}
}

int main() {
	check_cmp("1.0", "1.0", 0);
	check_cmp("1.0", "1.0.0", 0);
	check_cmp("1.0", "1.1", -1);
	check_cmp("1.1", "1.0", 1);
	check_cmp("1.1", "2.0", -1);
	check_cmp("2.0", "2.5", -1);
	check_cmp("2.5", "3.0", -1);
	check_cmp("3.0", "2.5", 1);
	check_cmp("1.10", "1.9", 1);
	check_cmp("1.9", "1.10", -1);
	check_cmp("1.4.2", "1.4.10", -1);
	check_cmp("1.4.2", "1.4", 1);
	check_cmp("1.4", "1.4.1", -1);
	check_cmp("7", "7.0.0", 0);
	check_cmp("01.002", "1.2", 0);
	check_bad("");
	check_bad(".");
	check_bad("1.");
	check_bad(".1");
	check_bad("1..2");
	check_bad("1.a");
	check_bad("1.0R");
	check_bad("-1.0");
	check_bad("1 .0");
	check_bad("99999999999.0");
	int result = 0;
	if (compare_mod_versions("1.x", "1.0", result)) {
		std::printf("FAIL: invalid string compared\n");
		failures++;
	}
	if (failures) {
		std::printf("%d failure(s)\n", failures);
		return 1;
	}
	std::printf("modversion: all tests passed\n");
	return 0;
}
