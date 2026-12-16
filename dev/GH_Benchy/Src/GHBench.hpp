#pragma once

#include <string>
#include <vector>

// GH Benchy
//
// Site planning sums from the Benchy Python tool. The pad grows from the
// house by the offset on each ticked side, then by the pad offsets. The pad's
// corner is the left and front pad offsets. The bench height is the average
// of the five reduced levels. Cut and fill are the mean of the levels above
// and below that bench, times the pad area. Section X runs along the site
// length from front left to front right, and section Y runs along the site
// width from front left to rear left.

enum class GHBenchResult
{
	Ok,
	Incomplete,
	Invalid
};

struct GHBenchView
{
	std::string status;
	std::string pad;
	std::string bench;
	std::string differences;
	std::string volumes;
	std::string sectionX;
	std::string sectionY;
	std::string copyText;
};

struct GHBenchPad
{
	double length = 0.0;
	double width = 0.0;
	double x = 0.0;
	double y = 0.0;
};

struct GHBenchNumbers
{
	double maxHeight = 0.0;
	double benchHeight = 0.0;
	double lowestDiff = 0.0;
	double highestDiff = 0.0;
	double cutVolume = 0.0;
	double fillVolume = 0.0;
	double sectionXGradient = 0.0;
	double sectionYGradient = 0.0;
};

bool CalculatePadArea (double houseLength, double houseWidth, double offset,
                       bool front, bool back, bool left, bool right,
                       double padFront, double padLeft, double padRight,
                       GHBenchPad& pad);

bool CalculateBench (double frontLeft, double frontRight, double rearLeft, double rearRight, double centre,
                     double siteLength, double siteWidth, const GHBenchPad& pad,
                     GHBenchNumbers& numbers, std::string& error);

struct SlabType
{
	std::string name;
	double heightMm = 0.0;
};

struct FloorLevels
{
	double finishedRl = 0.0;
	double alfrescoRl = 0.0;
	double backbladeRl = 0.0;
	double poolRl = 0.0;
};

// Bench RL and alfresco length are metres. Slab height is millimetres.
// Finished RL is the bench plus the slab. Alfresco is 70 mm below that.
// The backbladed surface is 200 mm below the finished RL. The pool allows
// another 70 mm plus a 1:100 fall along the alfresco length.
bool CalculateFloorLevels (double benchRl, double slabHeightMm, double alfrescoLengthM, FloorLevels& out);
bool LoadSlabs (const std::string& json, std::vector<SlabType>& out, std::string& error);
const char* DefaultSlabJson ();

class GHBenchModel
{
public:
	GHBenchResult Edit (const std::string& siteLength, const std::string& siteWidth,
	                    const std::string& houseLength, const std::string& houseWidth,
	                    const std::string& offset, bool front, bool back, bool left, bool right,
	                    const std::string& padFront, const std::string& padLeft, const std::string& padRight,
	                    const std::string& frontLeft, const std::string& frontRight,
	                    const std::string& rearLeft, const std::string& rearRight,
	                    const std::string& centre);

	const GHBenchView& View () const { return view; }

private:
	GHBenchView view;
};
