#include "check.h"

#include <cstring>

std::vector<Test>& tests() { static std::vector<Test> all; return all; }
int failures = 0;

/** Runs every test, or those whose name contains the first argument. */
int main(int count, char** words)
{
	int ran = 0, bad = 0;
	for (const Test& t : tests())
	{
		if (count > 1 && !std::strstr(t.name, words[1])) { continue; }
		const int before = failures;
		t.run();
		++ran;
		if (failures != before) { ++bad; std::printf("FAILED %s\n", t.name); }
	}
	std::printf("%d tests, %d failed\n", ran, bad);
	return bad || !ran ? 1 : 0;
}
