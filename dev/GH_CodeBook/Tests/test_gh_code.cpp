#include "../Src/GHCode.hpp"

#include <iostream>
#include <string>

static int fails = 0;

static void Expect (bool ok, const char* message)
{
	if (!ok) {
		std::cerr << message << "\n";
		++fails;
	}
}

int main ()
{
	std::vector<CodeVolume> volumes;
	std::string error;
	Expect (LoadCodeBook (DefaultCodeBookJson (), volumes, error), error.c_str ());
	Expect (volumes.size () == 4, "four volumes");
	Expect (volumes[0].name == "NCC 2022 Volume One", "volume one first");
	Expect (volumes[0].parts.size () == 9, "volume one sections");
	Expect (volumes[0].parts[0].code == "Section A", "section A first");
	Expect (volumes[0].parts.back ().code == "Section J", "section J last");
	Expect (volumes[2].parts[0].code == "Part 2" && volumes[2].parts.back ().code == "Part 13", "housing parts in order");
	bool sawH = false;
	for (const CodePart& p : volumes[0].parts)
		if (p.code == "Section H")
			sawH = true;
	Expect (!sawH, "volume one has no section H");
	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "GH Code Book list passed\n";
	return 0;
}
