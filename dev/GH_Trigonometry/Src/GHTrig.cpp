#include "GHTrig.hpp"

#include <cmath>
#include <cstdio>
#include <sstream>
#include <locale>
#include <cctype>

namespace
{

constexpr double kPi = 3.14159265358979323846;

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

ParseKind ParseNumber (const std::string& raw, double& value, bool& explicitNegative)
{
	const std::string s = TrimNumber (raw);
	explicitNegative = !s.empty () && s[0] == '-';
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

double SnapDisplay (double v)
{
	if (!std::isfinite (v))
		return v;
	if (std::fabs (v) < 1e-12)
		return 0.0;
	const double nearest = std::round (v);
	const double tol = std::max (1e-8, std::fabs (v) * 1e-10);
	if (std::fabs (v - nearest) <= tol)
		return nearest;
	return v;
}

std::string FormatNumber (double v, int decimals)
{
	v = SnapDisplay (v);
	char buf[64];
	std::snprintf (buf, sizeof (buf), "%.*f", decimals, v);
	std::string s (buf);
	const size_t dot = s.find ('.');
	if (dot != std::string::npos) {
		while (!s.empty () && s.back () == '0')
			s.pop_back ();
		if (!s.empty () && s.back () == '.')
			s.pop_back ();
	}
	if (s == "-0")
		s = "0";
	return s;
}

std::string FormatDegrees (double whole, bool negative)
{
	const std::string mag = FormatNumber (std::fabs (whole), 0);
	if (!negative)
		return mag;
	if (mag == "0")
		return "-0";
	return "-" + mag;
}

std::string Shown (const std::string& raw)
{
	const std::string s = TrimNumber (raw);
	if (s.empty ())
		return "0";
	return s;
}

bool IsVerticalAngle (double degrees)
{
	if (!std::isfinite (degrees))
		return false;
	double reduced = std::fmod (std::fabs (degrees), 180.0);
	if (reduced < 0.0)
		reduced += 180.0;
	return std::fabs (reduced - 90.0) <= 1e-6;
}

} // namespace

bool DmsToDecimal (double degrees, double minutes, double seconds, bool degreesNegative, double& decimal)
{
	if (!std::isfinite (degrees) || !std::isfinite (minutes) || !std::isfinite (seconds))
		return false;
	if (minutes < 0.0 || seconds < 0.0)
		return false;
	const double magnitude = std::fabs (degrees) + (minutes / 60.0) + (seconds / 3600.0);
	const bool negative = degreesNegative || degrees < 0.0;
	decimal = negative ? -magnitude : magnitude;
	return true;
}

bool DecimalToDms (double decimal, DmsValue& dms)
{
	if (!std::isfinite (decimal))
		return false;

	dms.negative = (decimal < 0.0) || (decimal == 0.0 && std::signbit (decimal));

	double totalSec = std::fabs (decimal) * 3600.0;
	totalSec = std::round (totalSec * 10000.0) / 10000.0;
	if (totalSec < 0.0)
		totalSec = 0.0;

	double degrees = std::floor ((totalSec / 3600.0) + 1e-9);
	double remainder = totalSec - (degrees * 3600.0);
	double minutes = std::floor ((remainder / 60.0) + 1e-9);
	double seconds = remainder - (minutes * 60.0);
	seconds = std::round (seconds * 10000.0) / 10000.0;
	if (seconds >= 60.0) {
		seconds = 0.0;
		minutes += 1.0;
	}
	if (minutes >= 60.0) {
		minutes -= 60.0;
		degrees += 1.0;
	}

	dms.degrees = degrees;
	dms.minutes = minutes;
	dms.seconds = seconds;
	return true;
}

bool DmsToAngle (double degrees, double minutes, double seconds, bool degreesNegative, double& angleDeg)
{
	// The slope angle is the decimal degree measure.
	return DmsToDecimal (degrees, minutes, seconds, degreesNegative, angleDeg);
}

bool AngleToDms (double angleDeg, DmsValue& dms)
{
	return DecimalToDms (angleDeg, dms);
}

bool AngleToRatio (double angleDeg, double& rise, double& run, bool& vertical)
{
	if (!std::isfinite (angleDeg))
		return false;

	const double rad = angleDeg * kPi / 180.0;
	vertical = IsVerticalAngle (angleDeg);
	if (vertical) {
		rise = std::sin (rad) >= 0.0 ? 1.0 : -1.0;
		run = 0.0;
		return true;
	}

	const double tangent = std::tan (rad);
	if (!std::isfinite (tangent)) {
		vertical = true;
		rise = std::sin (rad) >= 0.0 ? 1.0 : -1.0;
		run = 0.0;
		return true;
	}
	if (std::fabs (tangent) < 1e-15) {
		rise = 0.0;
		run = 1.0;
		return true;
	}

	rise = tangent > 0.0 ? 1.0 : -1.0;
	run = rise / tangent;
	return std::isfinite (run);
}

bool RatioToAngle (double rise, double run, double& angleDeg, bool& vertical)
{
	if (!std::isfinite (rise) || !std::isfinite (run))
		return false;
	if (rise == 0.0 && run == 0.0)
		return false;
	if (run == 0.0) {
		vertical = true;
		angleDeg = rise > 0.0 ? 90.0 : -90.0;
		return true;
	}
	vertical = false;
	angleDeg = std::atan (rise / run) * 180.0 / kPi;
	return std::isfinite (angleDeg);
}

bool AngleToPercentage (double angleDeg, double& percentage, bool& vertical)
{
	if (!std::isfinite (angleDeg))
		return false;
	vertical = IsVerticalAngle (angleDeg);
	if (vertical)
		return true;
	const double tangent = std::tan (angleDeg * kPi / 180.0);
	if (!std::isfinite (tangent)) {
		vertical = true;
		return true;
	}
	percentage = tangent * 100.0;
	return std::isfinite (percentage);
}

bool PercentageToAngle (double percentage, double& angleDeg)
{
	if (!std::isfinite (percentage))
		return false;
	angleDeg = std::atan (percentage / 100.0) * 180.0 / kPi;
	return std::isfinite (angleDeg);
}

bool PercentageToRatio (double percentage, double& rise, double& run)
{
	if (!std::isfinite (percentage))
		return false;
	if (percentage == 0.0) {
		rise = 0.0;
		run = 1.0;
		return true;
	}
	rise = percentage > 0.0 ? 1.0 : -1.0;
	run = rise * 100.0 / percentage;
	return std::isfinite (run);
}

bool RatioToPercentage (double rise, double run, double& percentage, bool& vertical)
{
	if (!std::isfinite (rise) || !std::isfinite (run))
		return false;
	if (rise == 0.0 && run == 0.0)
		return false;
	if (run == 0.0) {
		vertical = true;
		return true;
	}
	vertical = false;
	percentage = (rise / run) * 100.0;
	return std::isfinite (percentage);
}

bool SolveRatio (double rise, double run, GivenSide given, double givenValue,
                 double& height, double& length, double& slope, std::string& error)
{
	if (!std::isfinite (rise) || !std::isfinite (run) || !std::isfinite (givenValue)) {
		error = "Enter a number.";
		return false;
	}
	if (rise == 0.0 && run == 0.0) {
		error = "Rise and run cannot both be zero.";
		return false;
	}
	if (given == GivenSide::Slope && givenValue < 0.0) {
		error = "Slope length must be zero or more.";
		return false;
	}

	if (given == GivenSide::Height) {
		if (rise == 0.0) {
			if (std::fabs (givenValue) > 1e-9) {
				error = "Height must be zero when the rise is zero.";
				return false;
			}
			height = 0.0;
			slope = std::fabs (length);
			return true;
		}
		height = givenValue;
		length = height * run / rise;
		slope = std::hypot (height, length);
		return true;
	}

	if (given == GivenSide::Length) {
		if (run == 0.0) {
			if (std::fabs (givenValue) > 1e-9) {
				error = "Length must be zero when the run is zero.";
				return false;
			}
			length = 0.0;
			slope = std::fabs (height);
			return true;
		}
		length = givenValue;
		height = length * rise / run;
		slope = std::hypot (height, length);
		return true;
	}

	const double hyp = std::hypot (rise, run);
	height = givenValue * rise / hyp;
	length = givenValue * run / hyp;
	slope = givenValue;
	return true;
}

bool GHTrigModel::ApplyTriangle (std::string& error)
{
	double nextHeight = height;
	double nextLength = length;
	double nextSlope = slope;
	double givenValue = height;
	if (given == GivenSide::Length)
		givenValue = length;
	else if (given == GivenSide::Slope)
		givenValue = slope;

	if (!SolveRatio (rise, run, given, givenValue, nextHeight, nextLength, nextSlope, error))
		return false;

	height = nextHeight;
	length = nextLength;
	slope = nextSlope;
	return true;
}

void GHTrigModel::RebuildCopy ()
{
	view.copyText =
		"Degrees, minutes, seconds: " + view.degrees + "d " + view.minutes + "' " + view.seconds + "\"\n"
		"Decimal degrees: " + view.decimal + "\n"
		"Angle: " + view.angle + "\n"
		"Percentage: " + view.percentage + "\n"
		"Ratio (rise : run): " + view.rise + " : " + view.run + "\n"
		"Height (rise): " + view.height + "\n"
		"Length (run): " + view.length + "\n"
		"Slope length: " + view.slope;
}

void GHTrigModel::Publish ()
{
	DmsValue dms;
	if (!AngleToDms (angleDeg, dms)) {
		view.degrees = "";
		view.minutes = "";
		view.seconds = "";
	} else {
		view.degrees = FormatDegrees (dms.degrees, dms.negative);
		view.minutes = FormatNumber (dms.minutes, 0);
		view.seconds = FormatNumber (dms.seconds, 4);
	}

	view.decimal = FormatNumber (angleDeg, 8);
	view.angle = view.decimal;

	double percentage = 0.0;
	bool vertical = false;
	if (RatioToPercentage (rise, run, percentage, vertical) && !vertical)
		view.percentage = FormatNumber (percentage, 6);
	else if (vertical || IsVerticalAngle (angleDeg))
		view.percentage = "vertical";
	else
		view.percentage = "";

	view.rise = FormatNumber (rise, 8);
	view.run = FormatNumber (run, 8);
	view.height = FormatNumber (height, 6);
	view.length = FormatNumber (length, 6);
	view.slope = FormatNumber (slope, 6);
	RebuildCopy ();
}

GHTrigModel::GHTrigModel ()
{
	angleDeg = std::atan (0.25) * 180.0 / kPi;
	rise = 1.0;
	run = 4.0;
	height = 1000.0;
	length = 4000.0;
	slope = std::hypot (1000.0, 4000.0);
	given = GivenSide::Height;
	view.status.clear ();
	Publish ();
}

GHTrigResult GHTrigModel::EditDms (const std::string& degreesText, const std::string& minutesText, const std::string& secondsText)
{
	double degrees = 0.0;
	double minutes = 0.0;
	double seconds = 0.0;
	bool degreesNegative = false;
	bool minutesNegative = false;
	bool secondsNegative = false;

	const ParseKind degKind = ParseNumber (degreesText, degrees, degreesNegative);
	const ParseKind minKind = ParseNumber (minutesText, minutes, minutesNegative);
	const ParseKind secKind = ParseNumber (secondsText, seconds, secondsNegative);

	auto component = [] (ParseKind kind, const std::string& text, double& value, bool& negative) -> ParseKind {
		if (kind == ParseKind::Incomplete && TrimNumber (text).empty ()) {
			value = 0.0;
			negative = false;
			return ParseKind::Ok;
		}
		return kind;
	};

	const ParseKind degOk = component (degKind, degreesText, degrees, degreesNegative);
	const ParseKind minOk = component (minKind, minutesText, minutes, minutesNegative);
	const ParseKind secOk = component (secKind, secondsText, seconds, secondsNegative);
	if (degOk == ParseKind::Incomplete || minOk == ParseKind::Incomplete || secOk == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (degOk != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}
	if (minOk != ParseKind::Ok || secOk != ParseKind::Ok || minutes < 0.0 || seconds < 0.0 || minutesNegative || secondsNegative) {
		view.status = (minOk != ParseKind::Ok || secOk != ParseKind::Ok)
			? "Enter a number."
			: "Minutes and seconds cannot be negative.";
		return GHTrigResult::Invalid;
	}

	double decimal = 0.0;
	double angle = 0.0;
	const bool negative = degreesNegative || degrees < 0.0;
	if (!DmsToDecimal (degrees, minutes, seconds, negative, decimal) ||
	    !DmsToAngle (degrees, minutes, seconds, negative, angle) ||
	    !std::isfinite (decimal) || !std::isfinite (angle)) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	angleDeg = angle;
	bool vertical = false;
	double newRise = 0.0;
	double newRun = 0.0;
	if (!AngleToRatio (angleDeg, newRise, newRun, vertical)) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}
	rise = newRise;
	run = newRun;

	std::string error;
	const bool triangle = ApplyTriangle (error);
	view.status = triangle ? "" : error;
	Publish ();
	view.degrees = Shown (degreesText);
	view.minutes = Shown (minutesText);
	view.seconds = Shown (secondsText);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditDecimal (const std::string& text)
{
	double value = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, value, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	// Decimal degrees and the angle are the same degree measure.
	angleDeg = value;
	bool vertical = false;
	double newRise = 0.0;
	double newRun = 0.0;
	if (!AngleToRatio (angleDeg, newRise, newRun, vertical)) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}
	rise = newRise;
	run = newRun;

	std::string error;
	const bool triangle = ApplyTriangle (error);
	view.status = triangle ? "" : error;
	Publish ();
	view.decimal = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditAngle (const std::string& text)
{
	double value = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, value, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	angleDeg = value;
	bool vertical = false;
	double newRise = 0.0;
	double newRun = 0.0;
	DmsValue dms;
	double percentage = 0.0;
	// Angle to DMS and angle to percentage both follow from this degree measure.
	if (!AngleToDms (angleDeg, dms) || !AngleToPercentage (angleDeg, percentage, vertical) ||
	    !AngleToRatio (angleDeg, newRise, newRun, vertical)) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}
	rise = newRise;
	run = newRun;

	std::string error;
	const bool triangle = ApplyTriangle (error);
	view.status = triangle ? "" : error;
	Publish ();
	view.angle = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditPercentage (const std::string& text)
{
	double percentage = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, percentage, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	double angle = 0.0;
	double newRise = 0.0;
	double newRun = 0.0;
	if (!PercentageToAngle (percentage, angle) || !PercentageToRatio (percentage, newRise, newRun)) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	angleDeg = angle;
	rise = newRise;
	run = newRun;

	std::string error;
	const bool triangle = ApplyTriangle (error);
	view.status = triangle ? "" : error;
	Publish ();
	view.percentage = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditRatio (const std::string& riseText, const std::string& runText)
{
	double newRise = 0.0;
	double newRun = 0.0;
	bool riseNegative = false;
	bool runNegative = false;
	const ParseKind riseKind = ParseNumber (riseText, newRise, riseNegative);
	const ParseKind runKind = ParseNumber (runText, newRun, runNegative);

	auto component = [] (ParseKind kind, const std::string& text, double& value) -> ParseKind {
		if (kind == ParseKind::Incomplete && TrimNumber (text).empty ()) {
			value = 0.0;
			return ParseKind::Ok;
		}
		return kind;
	};
	const ParseKind riseOk = component (riseKind, riseText, newRise);
	const ParseKind runOk = component (runKind, runText, newRun);
	if (riseOk == ParseKind::Incomplete || runOk == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (riseOk != ParseKind::Ok || runOk != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}
	if (newRise == 0.0 && newRun == 0.0) {
		view.status = "Rise and run cannot both be zero.";
		return GHTrigResult::Invalid;
	}

	double angle = 0.0;
	bool vertical = false;
	double percentage = 0.0;
	if (!RatioToAngle (newRise, newRun, angle, vertical) ||
	    !RatioToPercentage (newRise, newRun, percentage, vertical)) {
		view.status = "Rise and run cannot both be zero.";
		return GHTrigResult::Invalid;
	}
	(void) percentage;

	angleDeg = angle;
	rise = newRise;
	run = newRun;

	std::string error;
	const bool triangle = ApplyTriangle (error);
	view.status = triangle ? "" : error;
	Publish ();
	view.rise = Shown (riseText);
	view.run = Shown (runText);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditHeight (const std::string& text)
{
	double value = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, value, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	double nextHeight = height;
	double nextLength = length;
	double nextSlope = slope;
	std::string error;
	if (!SolveRatio (rise, run, GivenSide::Height, value, nextHeight, nextLength, nextSlope, error)) {
		view.status = error;
		return GHTrigResult::Invalid;
	}

	height = nextHeight;
	length = nextLength;
	slope = nextSlope;
	given = GivenSide::Height;
	view.status.clear ();
	Publish ();
	view.height = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditLength (const std::string& text)
{
	double value = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, value, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	double nextHeight = height;
	double nextLength = length;
	double nextSlope = slope;
	std::string error;
	if (!SolveRatio (rise, run, GivenSide::Length, value, nextHeight, nextLength, nextSlope, error)) {
		view.status = error;
		return GHTrigResult::Invalid;
	}

	height = nextHeight;
	length = nextLength;
	slope = nextSlope;
	given = GivenSide::Length;
	view.status.clear ();
	Publish ();
	view.length = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}

GHTrigResult GHTrigModel::EditSlope (const std::string& text)
{
	double value = 0.0;
	bool negative = false;
	const ParseKind kind = ParseNumber (text, value, negative);
	if (kind == ParseKind::Incomplete) {
		view.status.clear ();
		return GHTrigResult::Incomplete;
	}
	if (kind != ParseKind::Ok) {
		view.status = "Enter a number.";
		return GHTrigResult::Invalid;
	}

	double nextHeight = height;
	double nextLength = length;
	double nextSlope = slope;
	std::string error;
	if (!SolveRatio (rise, run, GivenSide::Slope, value, nextHeight, nextLength, nextSlope, error)) {
		view.status = error;
		return GHTrigResult::Invalid;
	}

	height = nextHeight;
	length = nextLength;
	slope = nextSlope;
	given = GivenSide::Slope;
	view.status.clear ();
	Publish ();
	view.slope = Shown (text);
	RebuildCopy ();
	return GHTrigResult::Ok;
}
