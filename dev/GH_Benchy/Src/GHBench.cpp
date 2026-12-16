#include "GHBench.hpp"
#include "GhJson.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <locale>
#include <cctype>

namespace
{

std::string TrimNumber (const std::string& raw)
{
	size_t a = 0;
	while (a < raw.size () && std::isspace (static_cast<unsigned char> (raw[a])))
		a++;
	size_t b = raw.size ();
	while (b > a && std::isspace (static_cast<unsigned char> (raw[b - 1])))
		b--;
	std::string s = raw.substr (a, b - a);
	for (char& c : s)
		if (c == ',')
			c = '.';
	return s;
}

enum class ParseKind
{
	Ok,
	Incomplete,
	Invalid
};

ParseKind ParseNumber (const std::string& raw, double& value)
{
	const std::string s = TrimNumber (raw);
	if (s.empty () || s == "+" || s == "-" || s == "." || s == "+." || s == "-.")
		return ParseKind::Incomplete;

	std::istringstream in (s);
	in.imbue (std::locale::classic ());
	double parsed = 0.0;
	in >> parsed;
	if (!in || in.peek () != EOF || !std::isfinite (parsed))
		return ParseKind::Invalid;
	value = parsed;
	return ParseKind::Ok;
}

std::string Format2 (double v)
{
	char buf[64];
	std::snprintf (buf, sizeof (buf), "%.2f", v);
	return buf;
}

std::string FormatPercent (double fraction)
{
	char buf[64];
	std::snprintf (buf, sizeof (buf), "%.2f%%", fraction * 100.0);
	return buf;
}

} // namespace

bool CalculatePadArea (double houseLength, double houseWidth, double offset,
                       bool front, bool back, bool left, bool right,
                       double padFront, double padLeft, double padRight,
                       GHBenchPad& pad)
{
	if (!std::isfinite (houseLength) || !std::isfinite (houseWidth) || !std::isfinite (offset) ||
	    !std::isfinite (padFront) || !std::isfinite (padLeft) || !std::isfinite (padRight))
		return false;

	double length = houseLength;
	double width = houseWidth;
	if (front)
		length += offset;
	if (back)
		length += offset;
	if (left)
		width += offset;
	if (right)
		width += offset;
	length += padFront;
	width += padLeft + padRight;

	pad.length = length;
	pad.width = width;
	pad.x = padLeft;
	pad.y = padFront;
	return true;
}

bool CalculateBench (double frontLeft, double frontRight, double rearLeft, double rearRight, double centre,
                     double siteLength, double siteWidth, const GHBenchPad& pad,
                     GHBenchNumbers& numbers, std::string& error)
{
	const double levels[5] = { frontLeft, frontRight, rearLeft, rearRight, centre };
	for (double level : levels) {
		if (!std::isfinite (level)) {
			error = "Enter a number for each reduced level.";
			return false;
		}
	}
	if (!(siteLength > 0.0) || !(siteWidth > 0.0)) {
		error = "Site length and width must be greater than zero.";
		return false;
	}

	double sum = 0.0;
	double maxHeight = levels[0];
	double minHeight = levels[0];
	for (double level : levels) {
		sum += level;
		if (level > maxHeight)
			maxHeight = level;
		if (level < minHeight)
			minHeight = level;
	}
	const double bench = sum / 5.0;
	double cut = 0.0;
	double fill = 0.0;
	for (double level : levels) {
		if (level > bench)
			cut += level - bench;
		else if (level < bench)
			fill += bench - level;
	}
	const double padArea = pad.length * pad.width;
	cut = (cut / 5.0) * padArea;
	fill = (fill / 5.0) * padArea;

	numbers.maxHeight = maxHeight;
	numbers.benchHeight = bench;
	numbers.lowestDiff = bench - minHeight;
	numbers.highestDiff = maxHeight - bench;
	numbers.cutVolume = cut;
	numbers.fillVolume = fill;
	numbers.sectionXGradient = (frontRight - frontLeft) / siteLength;
	numbers.sectionYGradient = (rearLeft - frontLeft) / siteWidth;
	error.clear ();
	return true;
}

GHBenchResult GHBenchModel::Edit (const std::string& siteLength, const std::string& siteWidth,
                                  const std::string& houseLength, const std::string& houseWidth,
                                  const std::string& offset, bool front, bool back, bool left, bool right,
                                  const std::string& padFront, const std::string& padLeft, const std::string& padRight,
                                  const std::string& frontLeft, const std::string& frontRight,
                                  const std::string& rearLeft, const std::string& rearRight,
                                  const std::string& centre)
{
	const std::string* texts[] = {
		&siteLength, &siteWidth, &houseLength, &houseWidth, &offset,
		&padFront, &padLeft, &padRight,
		&frontLeft, &frontRight, &rearLeft, &rearRight, &centre
	};
	double values[13];
	for (int i = 0; i < 13; i++) {
		const ParseKind kind = ParseNumber (*texts[i], values[i]);
		if (kind == ParseKind::Incomplete) {
			view.status = "Fill in the site, the house, the offset, the pad offsets and the five reduced levels.";
			return GHBenchResult::Incomplete;
		}
		if (kind != ParseKind::Ok) {
			view.status = "Enter a number.";
			return GHBenchResult::Invalid;
		}
	}
	if (!(values[2] > 0.0) || !(values[3] > 0.0)) {
		view.status = "House length and width must be greater than zero.";
		return GHBenchResult::Invalid;
	}

	GHBenchPad pad;
	if (!CalculatePadArea (values[2], values[3], values[4], front, back, left, right,
	                       values[5], values[6], values[7], pad)) {
		view.status = "Enter a number.";
		return GHBenchResult::Invalid;
	}

	GHBenchNumbers numbers;
	std::string error;
	if (!CalculateBench (values[8], values[9], values[10], values[11], values[12],
	                     values[0], values[1], pad, numbers, error)) {
		view.status = error;
		return GHBenchResult::Invalid;
	}

	view.pad = "Pad " + Format2 (pad.length) + " x " + Format2 (pad.width) +
	           " at " + Format2 (pad.x) + ", " + Format2 (pad.y);
	view.bench = "Bench height " + Format2 (numbers.benchHeight) + "    Max " + Format2 (numbers.maxHeight);
	view.differences = "Lowest difference " + Format2 (numbers.lowestDiff) +
	                   "    Highest difference " + Format2 (numbers.highestDiff);
	view.volumes = "Cut " + Format2 (numbers.cutVolume) + "    Fill " + Format2 (numbers.fillVolume);
	view.sectionX = "Section X  " + Format2 (values[8]) + " to " + Format2 (values[9]) +
	                "    Gradient " + FormatPercent (numbers.sectionXGradient);
	view.sectionY = "Section Y  " + Format2 (values[8]) + " to " + Format2 (values[10]) +
	                "    Gradient " + FormatPercent (numbers.sectionYGradient);
	view.status = "Bench height is the average of the five reduced levels.";
	view.copyText =
		view.pad + "\n" +
		view.bench + "\n" +
		view.differences + "\n" +
		view.volumes + "\n" +
		view.sectionX + "\n" +
		view.sectionY;
	return GHBenchResult::Ok;
}

const char kDefaultSlabs[] = R"JSON({
  "slabs": [
    { "name": "100 mm conventional slab", "height_mm": 100 },
    { "name": "110 mm waffle pod", "height_mm": 110 },
    { "name": "150 mm slab", "height_mm": 150 },
    { "name": "300 mm raft slab", "height_mm": 300 }
  ]
}
)JSON";

const char* DefaultSlabJson ()
{
	return kDefaultSlabs;
}

bool CalculateFloorLevels (double benchRl, double slabHeightMm, double alfrescoLengthM, FloorLevels& out)
{
	if (!std::isfinite (benchRl) || !std::isfinite (slabHeightMm) || !std::isfinite (alfrescoLengthM))
		return false;
	if (slabHeightMm < 0.0 || alfrescoLengthM < 0.0)
		return false;
	out.finishedRl = benchRl + slabHeightMm / 1000.0;
	out.alfrescoRl = out.finishedRl - 0.070;
	out.backbladeRl = out.finishedRl - 0.200;
	out.poolRl = out.alfrescoRl - 0.070 - (alfrescoLengthM / 100.0);
	return true;
}

bool LoadSlabs (const std::string& json, std::vector<SlabType>& out, std::string& error)
{
	out.clear ();
	GhValue root;
	if (!GhParse (json, root, error))
		return false;
	if (root.kind != GhValue::Object) {
		error = "The slab file must be a JSON object.";
		return false;
	}
	for (const GhValue& row : root.List ("slabs")) {
		if (row.kind != GhValue::Object) {
			error = "A slab must be an object.";
			return false;
		}
		SlabType slab;
		slab.name = row.Text ("name");
		const GhValue* height = row.Get ("height_mm");
		if (slab.name.empty () || height == nullptr || height->kind != GhValue::Number) {
			error = "Each slab needs a name and a height_mm.";
			return false;
		}
		slab.heightMm = height->n;
		out.push_back (slab);
	}
	if (out.empty ()) {
		error = "The slab file has no slab types.";
		return false;
	}
	error.clear ();
	return true;
}
