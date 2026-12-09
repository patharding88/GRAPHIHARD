#include "../Src/GHScheme.hpp"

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
	std::vector<SchemeCategory> cats;
	std::string error;
	Expect (LoadScheme (DefaultSchemeJson (), cats, error), error.c_str ());
	Expect (cats.size () == 3, "three categories");
	Expect (cats[0].name == "QDC", "QDC category");
	Expect (!cats[0].groups.empty () && cats[0].groups[0].name == "Mandatory", "Mandatory group");
	Expect (!cats[0].groups[0].items.empty () && cats[0].groups[0].items[0].name == "MP 1.1", "MP 1.1");
	Expect (cats[0].groups[0].items[0].url.find ("queensland-housing-code") != std::string::npos, "QDC link");
	Expect (cats[2].name == "Councils", "council category");
	Expect (!cats[2].groups.empty () && cats[2].groups[0].name == "Brisbane City Council (BCC)", "Brisbane group");
	Expect (cats[1].groups[0].items[1].url.find ("smarterwx.1100.com.au") != std::string::npos, "Dial Before You Dig link");
	Expect (!LoadScheme ("[]", cats, error), "rejects an array");
	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "GH Planning Scheme list passed\n";
	return 0;
}
