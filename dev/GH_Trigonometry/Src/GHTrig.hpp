#pragma once

#include <string>

// GH Trigonometry
//
// One slope, written a few different ways. Ratio is always rise then run,
// so 1:4 means one unit of rise for every four units of run (25%, about 14.04°).
//
//   Degrees, minutes, seconds   14d 2' 10.4765"
//   Decimal degrees             14.03624347
//   Angle                       the same degree measure as decimal degrees
//   Percentage                  rise / run * 100     (vertical has no finite percentage)
//   Ratio                       rise : run
//
// The ratio calculator takes that rise : run plus a height (the rise), a
// length (the run) or the slope length, and works out the other two sides.

struct DmsValue
{
	double degrees = 0.0;   // whole degrees, zero or positive
	double minutes = 0.0;   // 0 .. 59 when produced from a decimal degree value
	double seconds = 0.0;
	bool negative = false;
};

enum class GivenSide
{
	Height,
	Length,
	Slope
};

// 1. Degrees / minutes / seconds  <->  decimal degrees.
// minutes and seconds must be zero or positive. 60 or more is carried.
// degreesNegative covers a negative zero degree, where the degrees value is 0.
bool DmsToDecimal (double degrees, double minutes, double seconds, bool degreesNegative, double& decimal);
bool DecimalToDms (double decimal, DmsValue& dms);

// 2. Degrees / minutes / seconds  <->  angle.
// The angle is the degree measure, the same number as decimal degrees.
bool DmsToAngle (double degrees, double minutes, double seconds, bool degreesNegative, double& angleDeg);
bool AngleToDms (double angleDeg, DmsValue& dms);

// 3. Angle  <->  ratio (rise, then run). vertical is set when the run is zero.
bool AngleToRatio (double angleDeg, double& rise, double& run, bool& vertical);
bool RatioToAngle (double rise, double run, double& angleDeg, bool& vertical);

// 4. Angle  <->  percentage. vertical is set at 90° + 180°k, where tan is undefined.
bool AngleToPercentage (double angleDeg, double& percentage, bool& vertical);
bool PercentageToAngle (double percentage, double& angleDeg);

// 5. Percentage  <->  ratio.
bool PercentageToRatio (double percentage, double& rise, double& run);
bool RatioToPercentage (double rise, double run, double& percentage, bool& vertical);

// 6. Ratio calculator. height is the rise, length is the run, slope is the
// hypotenuse. On failure the out sides are left alone and error is set.
bool SolveRatio (double rise, double run, GivenSide given, double givenValue,
                 double& height, double& length, double& slope, std::string& error);

struct GHTrigView
{
	std::string degrees;
	std::string minutes;
	std::string seconds;
	std::string decimal;
	std::string angle;
	std::string percentage;
	std::string rise;
	std::string run;
	std::string height;
	std::string length;
	std::string slope;
	std::string status;
	std::string copyText;
};

enum class GHTrigResult
{
	Ok,
	Incomplete,
	Invalid
};

// Live converter. Editing any field updates the others. The field being
// typed is left as the user wrote it; the rest are rewritten.
class GHTrigModel
{
	double angleDeg = 0.0;
	double rise = 1.0;
	double run = 4.0;
	double height = 1000.0;
	double length = 4000.0;
	double slope = 0.0;
	GivenSide given = GivenSide::Height;
	GHTrigView view;

	bool ApplyTriangle (std::string& error);
	void Publish ();
	void RebuildCopy ();

public:
	GHTrigModel ();

	const GHTrigView& View () const { return view; }

	GHTrigResult EditDms (const std::string& degrees, const std::string& minutes, const std::string& seconds);
	GHTrigResult EditDecimal (const std::string& text);
	GHTrigResult EditAngle (const std::string& text);
	GHTrigResult EditPercentage (const std::string& text);
	GHTrigResult EditRatio (const std::string& riseText, const std::string& runText);
	GHTrigResult EditHeight (const std::string& text);
	GHTrigResult EditLength (const std::string& text);
	GHTrigResult EditSlope (const std::string& text);
};
