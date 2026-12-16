#include "../Src/GHBench.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{

int failures = 0;

void Expect (bool ok, const char* name)
{
	if (!ok) {
		std::cerr << "FAIL " << name << "\n";
		failures++;
	}
}

void ExpectNear (double got, double want, double tol, const char* name)
{
	if (!(std::fabs (got - want) <= tol)) {
		std::cerr << "FAIL " << name << " got " << got << " want " << want << "\n";
		failures++;
	}
}

void ExpectEq (const std::string& got, const std::string& want, const char* name)
{
	if (got != want) {
		std::cerr << "FAIL " << name << " got [" << got << "] want [" << want << "]\n";
		failures++;
	}
}

} // namespace

int main ()
{
	GHBenchPad pad;
	Expect (CalculatePadArea (10.0, 8.0, 1.0, true, false, true, false, 2.0, 0.5, 0.5, pad), "pad");
	ExpectNear (pad.length, 13.0, 0.0, "pad length");
	ExpectNear (pad.width, 10.0, 0.0, "pad width");
	ExpectNear (pad.x, 0.5, 0.0, "pad x");
	ExpectNear (pad.y, 2.0, 0.0, "pad y");

	GHBenchNumbers numbers;
	std::string error;
	Expect (CalculateBench (10.0, 12.0, 8.0, 14.0, 11.0, 20.0, 10.0, pad, numbers, error), "bench");
	ExpectNear (numbers.benchHeight, 11.0, 1e-12, "average");
	ExpectNear (numbers.maxHeight, 14.0, 0.0, "max");
	ExpectNear (numbers.lowestDiff, 3.0, 1e-12, "lowest");
	ExpectNear (numbers.highestDiff, 3.0, 1e-12, "highest");
	ExpectNear (numbers.cutVolume, 104.0, 1e-9, "cut");
	ExpectNear (numbers.fillVolume, 104.0, 1e-9, "fill");
	ExpectNear (numbers.sectionXGradient, 0.1, 1e-12, "section x");
	ExpectNear (numbers.sectionYGradient, -0.2, 1e-12, "section y");

	GHBenchPad plain;
	Expect (CalculatePadArea (10.0, 8.0, 5.0, false, false, false, false, 0.0, 0.0, 0.0, plain), "unticked pad");
	ExpectNear (plain.length, 10.0, 0.0, "unticked length");
	ExpectNear (plain.width, 8.0, 0.0, "unticked width");

	GHBenchModel model;
	Expect (model.Edit ("", "10", "10", "8", "1", true, false, true, false,
	                    "2", "0.5", "0.5", "10", "12", "8", "14", "11") == GHBenchResult::Incomplete,
	        "empty site length");
	ExpectEq (model.View ().status,
	          "Fill in the site, the house, the offset, the pad offsets and the five reduced levels.",
	          "incomplete status");
	Expect (model.View ().pad.empty (), "incomplete keeps the pad blank");

	Expect (model.Edit ("20", "10", "10", "8", "1", true, false, true, false,
	                    "2", "0.5", "0.5", "10", "12", "8", "14", "11") == GHBenchResult::Ok,
	        "example");
	ExpectEq (model.View ().pad, "Pad 13.00 x 10.00 at 0.50, 2.00", "pad text");
	ExpectEq (model.View ().bench, "Bench height 11.00    Max 14.00", "bench text");
	ExpectEq (model.View ().differences, "Lowest difference 3.00    Highest difference 3.00", "diff text");
	ExpectEq (model.View ().volumes, "Cut 104.00    Fill 104.00", "volume text");

	FloorLevels levels;
	Expect (CalculateFloorLevels (10.0, 300.0, 4.0, levels), "floor levels");
	ExpectNear (levels.finishedRl, 10.300, 1e-12, "finished rl");
	ExpectNear (levels.alfrescoRl, 10.230, 1e-12, "alfresco rl");
	ExpectNear (levels.backbladeRl, 10.100, 1e-12, "backblade");
	ExpectNear (levels.poolRl, 10.120, 1e-12, "pool rl");
	std::vector<SlabType> slabs;
	std::string slabError;
	Expect (LoadSlabs (DefaultSlabJson (), slabs, slabError), "slab json");
	Expect (slabs.size () == 4 && slabs[0].name == "100 mm conventional slab" && slabs[0].heightMm == 100.0, "first slab");
	Expect (!LoadSlabs ("{}", slabs, slabError), "empty slab file");
	ExpectEq (model.View ().sectionX, "Section X  10.00 to 12.00    Gradient 10.00%", "section x text");
	ExpectEq (model.View ().sectionY, "Section Y  10.00 to 8.00    Gradient -20.00%", "section y text");
	Expect (model.View ().copyText.find ("Cut 104.00") != std::string::npos, "copy includes cut");

	Expect (model.Edit ("20", "10", "10", "8", "nope", true, false, true, false,
	                    "2", "0.5", "0.5", "10", "12", "8", "14", "11") == GHBenchResult::Invalid,
	        "bad offset");
	ExpectEq (model.View ().status, "Enter a number.", "invalid status");
	ExpectEq (model.View ().pad, "Pad 13.00 x 10.00 at 0.50, 2.00", "invalid keeps the last pad");

	Expect (model.Edit ("0", "10", "10", "8", "1", false, false, false, false,
	                    "0", "0", "0", "10", "12", "8", "14", "11") == GHBenchResult::Invalid,
	        "zero site");
	ExpectEq (model.View ().status, "Site length and width must be greater than zero.", "zero site status");

	Expect (model.Edit ("20,5", "10", "10", "8", "1", false, false, false, false,
	                    "0", "0", "0", "10", "12", "8", "14", "11") == GHBenchResult::Ok,
	        "comma decimal");
	Expect (model.View ().sectionX.find ("Gradient 9.76%") != std::string::npos, "comma site length");

	if (failures != 0) {
		std::cerr << failures << " failed\n";
		return EXIT_FAILURE;
	}
	std::cout << "GH Benchy calculations passed\n";
	return EXIT_SUCCESS;
}
