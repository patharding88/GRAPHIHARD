#include "../Src/GHMaps.hpp"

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
	const MapSet empty = MapsFor ("  ");
	Expect (empty.google == "https://www.google.com/maps", "google home");
	Expect (empty.nearmap.find ("nearmap.com") != std::string::npos, "nearmap home");
	Expect (empty.qld.find ("qldglobe") != std::string::npos, "qld home");

	const MapSet found = MapsFor ("12 Queen Street Brisbane");
	Expect (found.google.find ("query=12%20Queen%20Street%20Brisbane") != std::string::npos, "google query");
	Expect (found.nearmap.find ("q=12%20Queen%20Street%20Brisbane") != std::string::npos, "nearmap query");
	Expect (found.qld.find ("search=12%20Queen%20Street%20Brisbane") != std::string::npos, "qld query");
	Expect (PercentEncode ("a b") == "a%20b", "space encoding");

	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "GH Mapping links passed\n";
	return 0;
}
