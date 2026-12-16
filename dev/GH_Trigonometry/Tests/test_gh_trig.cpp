#include "../Src/GHTrig.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{

int gFailures = 0;

void Expect (bool ok, const char* what)
{
	if (ok)
		return;
	std::cerr << "FAIL " << what << "\n";
	gFailures++;
}

void ExpectEq (const std::string& got, const std::string& want, const char* what)
{
	if (got == want)
		return;
	std::cerr << "FAIL " << what << "\n  got  [" << got << "]\n  want [" << want << "]\n";
	gFailures++;
}

void ExpectNear (double got, double want, double tol, const char* what)
{
	if (std::isfinite (got) && std::fabs (got - want) <= tol)
		return;
	std::cerr << "FAIL " << what << "\n  got  " << got << "\n  want " << want << "\n";
	gFailures++;
}

const double kPi = 3.14159265358979323846;

} // namespace

int main ()
{
	// 1. DMS <-> decimal degrees.
	{
		double decimal = 0.0;
		Expect (DmsToDecimal (36.0, 30.0, 0.0, false, decimal), "dms to decimal ok");
		ExpectNear (decimal, 36.5, 1e-12, "36d 30' is 36.5");

		DmsValue dms;
		Expect (DecimalToDms (36.5, dms), "decimal to dms ok");
		ExpectNear (dms.degrees, 36.0, 0.0, "36.5 degrees");
		ExpectNear (dms.minutes, 30.0, 0.0, "36.5 minutes");
		ExpectNear (dms.seconds, 0.0, 1e-9, "36.5 seconds");
		Expect (!dms.negative, "36.5 is positive");

		Expect (DecimalToDms (10.1, dms), "10.1 to dms");
		ExpectNear (dms.degrees, 10.0, 0.0, "10.1 degrees");
		ExpectNear (dms.minutes, 6.0, 0.0, "10.1 minutes");
		ExpectNear (dms.seconds, 0.0, 1e-9, "10.1 seconds, carried");

		Expect (DecimalToDms (-30.5, dms), "negative decimal to dms");
		Expect (dms.negative, "negative flag");
		ExpectNear (dms.degrees, 30.0, 0.0, "negative degrees magnitude");
		ExpectNear (dms.minutes, 30.0, 0.0, "negative minutes");

		double back = 0.0;
		Expect (DmsToDecimal (0.0, 30.0, 0.0, true, back), "negative zero degrees");
		ExpectNear (back, -0.5, 1e-12, "-0d 30' is -0.5");
	}

	// 2. DMS <-> angle. The angle is the same degree measure as decimal degrees.
	{
		double decimal = 0.0;
		double angle = 0.0;
		Expect (DmsToDecimal (14.0, 2.0, 10.4765, false, decimal), "dms decimal");
		Expect (DmsToAngle (14.0, 2.0, 10.4765, false, angle), "dms angle");
		ExpectNear (angle, decimal, 0.0, "angle matches decimal degrees");

		DmsValue fromDecimal;
		DmsValue fromAngle;
		Expect (DecimalToDms (angle, fromDecimal) && AngleToDms (angle, fromAngle), "back to dms");
		ExpectNear (fromAngle.degrees, fromDecimal.degrees, 0.0, "angle dms degrees");
		ExpectNear (fromAngle.minutes, fromDecimal.minutes, 0.0, "angle dms minutes");
		ExpectNear (fromAngle.seconds, fromDecimal.seconds, 1e-9, "angle dms seconds");
	}

	// 3, 4 and 5. Angle, percentage and ratio, both directions. 1:4 is rise then run.
	{
		const double angle14 = std::atan (0.25) * 180.0 / kPi;
		double rise = 0.0;
		double run = 0.0;
		bool vertical = true;
		Expect (AngleToRatio (angle14, rise, run, vertical), "angle to ratio");
		Expect (!vertical, "1:4 is not vertical");
		ExpectNear (rise, 1.0, 1e-9, "rise normalises to 1");
		ExpectNear (run, 4.0, 1e-8, "run is 4");

		double back = 0.0;
		Expect (RatioToAngle (1.0, 4.0, back, vertical), "ratio to angle");
		ExpectNear (back, angle14, 1e-10, "1:4 angle");

		double percentage = 0.0;
		Expect (AngleToPercentage (angle14, percentage, vertical), "angle to percentage");
		Expect (!vertical, "percentage is finite");
		ExpectNear (percentage, 25.0, 1e-8, "1:4 is 25 percent");

		double fromPct = 0.0;
		Expect (PercentageToAngle (25.0, fromPct), "percentage to angle");
		ExpectNear (fromPct, angle14, 1e-10, "25 percent angle");

		Expect (PercentageToRatio (25.0, rise, run), "percentage to ratio");
		ExpectNear (rise, 1.0, 0.0, "25 percent rise");
		ExpectNear (run, 4.0, 1e-12, "25 percent run");

		Expect (RatioToPercentage (1.0, 4.0, percentage, vertical), "ratio to percentage");
		ExpectNear (percentage, 25.0, 1e-12, "ratio percentage");
		Expect (!vertical, "ratio percentage finite");

		Expect (RatioToPercentage (2.0, 8.0, percentage, vertical), "2:8 percentage");
		ExpectNear (percentage, 25.0, 1e-12, "2:8 is 25 percent");

		Expect (AngleToPercentage (45.0, percentage, vertical), "45 degrees");
		ExpectNear (percentage, 100.0, 1e-8, "45 degrees is 100 percent");
		Expect (AngleToRatio (45.0, rise, run, vertical), "45 ratio");
		ExpectNear (rise, 1.0, 1e-9, "45 rise");
		ExpectNear (run, 1.0, 1e-8, "45 run");

		Expect (AngleToPercentage (0.0, percentage, vertical), "flat percentage");
		ExpectNear (percentage, 0.0, 1e-12, "flat is 0 percent");
		Expect (AngleToRatio (0.0, rise, run, vertical), "flat ratio");
		ExpectNear (rise, 0.0, 0.0, "flat rise");
		ExpectNear (run, 1.0, 0.0, "flat run");

		Expect (AngleToPercentage (90.0, percentage, vertical) && vertical, "90 is vertical");
		Expect (AngleToRatio (90.0, rise, run, vertical) && vertical, "90 ratio vertical");
		ExpectNear (rise, 1.0, 0.0, "vertical rise");
		ExpectNear (run, 0.0, 0.0, "vertical run");
		Expect (AngleToRatio (-90.0, rise, run, vertical) && vertical, "negative vertical");
		ExpectNear (rise, -1.0, 0.0, "fall vertical rise");

		Expect (!RatioToAngle (0.0, 0.0, back, vertical), "0:0 rejected");
		Expect (!RatioToPercentage (0.0, 0.0, percentage, vertical), "0:0 percentage rejected");
	}

	// 6. Ratio calculator. Height is the rise, length is the run.
	{
		double height = 0.0;
		double length = 0.0;
		double slope = 0.0;
		std::string error;
		Expect (SolveRatio (1.0, 4.0, GivenSide::Height, 2400.0, height, length, slope, error), "height over 1:4");
		ExpectNear (height, 2400.0, 1e-9, "height kept");
		ExpectNear (length, 9600.0, 1e-9, "length is four times the height");
		ExpectNear (slope, std::hypot (2400.0, 9600.0), 1e-6, "slope length");

		Expect (SolveRatio (1.0, 4.0, GivenSide::Length, 9600.0, height, length, slope, error), "length over 1:4");
		ExpectNear (height, 2400.0, 1e-9, "height from length");
		ExpectNear (length, 9600.0, 1e-9, "length kept");

		const double hyp = std::hypot (1.0, 4.0);
		Expect (SolveRatio (1.0, 4.0, GivenSide::Slope, 1000.0 * hyp, height, length, slope, error), "slope over 1:4");
		ExpectNear (height, 1000.0, 1e-6, "height from slope");
		ExpectNear (length, 4000.0, 1e-6, "length from slope");

		Expect (!SolveRatio (0.0, 1.0, GivenSide::Height, 10.0, height, length, slope, error), "flat rejects a height");
		ExpectEq (error, "Height must be zero when the rise is zero.", "flat height message");
		Expect (!SolveRatio (1.0, 0.0, GivenSide::Length, 10.0, height, length, slope, error), "vertical rejects a length");
		Expect (!SolveRatio (1.0, 4.0, GivenSide::Slope, -1.0, height, length, slope, error), "negative slope rejected");
	}

	// The palette model keeps every field in step, including both directions.
	{
		GHTrigModel model;
		const GHTrigView& view = model.View ();
		ExpectEq (view.rise, "1", "example rise");
		ExpectEq (view.run, "4", "example run");
		ExpectEq (view.percentage, "25", "example percentage");
		ExpectEq (view.height, "1000", "example height");
		ExpectEq (view.length, "4000", "example length");
		ExpectEq (view.slope, "4123.105626", "example slope length");
		ExpectEq (view.degrees, "14", "example degrees");
		ExpectEq (view.minutes, "2", "example minutes");
		ExpectEq (view.seconds, "10.4765", "example seconds");
		ExpectEq (view.decimal, view.angle, "decimal and angle start equal");
		Expect (view.copyText.find ("Ratio (rise : run): 1 : 4") != std::string::npos, "copy shows rise then run");

		Expect (model.EditDms ("36", "30", "0") == GHTrigResult::Ok, "edit dms");
		ExpectEq (view.decimal, "36.5", "dms to decimal field");
		ExpectEq (view.angle, "36.5", "dms to angle field");

		Expect (model.EditDecimal ("10.1") == GHTrigResult::Ok, "edit decimal");
		ExpectEq (view.angle, "10.1", "decimal to angle");
		ExpectEq (view.degrees, "10", "decimal to degrees");
		ExpectEq (view.minutes, "6", "decimal to minutes");
		ExpectEq (view.seconds, "0", "decimal to seconds");

		Expect (model.EditAngle ("-30.5") == GHTrigResult::Ok, "edit angle");
		ExpectEq (view.decimal, "-30.5", "angle to decimal");
		ExpectEq (view.degrees, "-30", "angle to signed degrees");
		ExpectEq (view.minutes, "30", "angle minutes");
		ExpectEq (view.seconds, "0", "angle seconds");

		Expect (model.EditDecimal ("-0.5") == GHTrigResult::Ok, "negative half degree");
		ExpectEq (view.degrees, "-0", "sign stays on a zero degree");
		ExpectEq (view.minutes, "30", "half degree minutes");
		Expect (model.EditDms ("-0", "30", "0") == GHTrigResult::Ok, "type negative zero dms");
		ExpectEq (view.decimal, "-0.5", "negative zero dms to decimal");
		ExpectEq (view.angle, "-0.5", "negative zero dms to angle");

		Expect (model.EditPercentage ("25") == GHTrigResult::Ok, "edit percentage");
		ExpectEq (view.rise, "1", "percentage to rise");
		ExpectEq (view.run, "4", "percentage to run");
		ExpectNear (std::stod (view.angle), std::atan (0.25) * 180.0 / kPi, 1e-8, "percentage to angle");

		Expect (model.EditRatio ("2", "8") == GHTrigResult::Ok, "edit ratio 2:8");
		ExpectEq (view.rise, "2", "typed rise is kept");
		ExpectEq (view.run, "8", "typed run is kept");
		ExpectEq (view.percentage, "25", "2:8 to percentage");
		Expect (model.EditAngle (view.angle) == GHTrigResult::Ok, "angle normalises the ratio");
		ExpectEq (view.rise, "1", "normalised rise");
		ExpectEq (view.run, "4", "normalised run");

		Expect (model.EditRatio ("1", "4") == GHTrigResult::Ok, "back to 1:4");
		Expect (model.EditHeight ("2400") == GHTrigResult::Ok, "height over 1:4");
		ExpectEq (view.height, "2400", "typed height kept");
		ExpectEq (view.length, "9600", "length from height");
		Expect (model.EditLength ("9600") == GHTrigResult::Ok, "length over 1:4");
		ExpectEq (view.height, "2400", "height from length");
		ExpectEq (view.length, "9600", "typed length kept");

		const std::string slopeText = view.slope;
		Expect (model.EditSlope (slopeText) == GHTrigResult::Ok, "slope length over 1:4");
		ExpectNear (std::stod (view.height), 2400.0, 1e-3, "height from typed slope");
		ExpectNear (std::stod (view.length), 9600.0, 1e-3, "length from typed slope");

		Expect (model.EditPercentage ("-25") == GHTrigResult::Ok, "falling grade");
		ExpectEq (view.rise, "-1", "fall rise");
		ExpectEq (view.run, "4", "fall run");

		Expect (model.EditAngle ("90") == GHTrigResult::Ok, "vertical angle");
		ExpectEq (view.percentage, "vertical", "vertical percentage");
		ExpectEq (view.rise, "1", "vertical rise field");
		ExpectEq (view.run, "0", "vertical run field");

		Expect (model.EditRatio ("1", "4") == GHTrigResult::Ok, "restore 1:4");
		Expect (model.EditDms ("14", "75", "0") == GHTrigResult::Ok, "minutes over 60 are carried");
		ExpectNear (std::stod (view.decimal), 15.25, 1e-12, "75 minutes is 1 degree 15 minutes");

		const std::string kept = view.decimal;
		Expect (model.EditDecimal ("-") == GHTrigResult::Incomplete, "minus alone is incomplete");
		ExpectEq (view.decimal, kept, "incomplete edit leaves the other fields");
		Expect (model.EditDecimal ("abc") == GHTrigResult::Invalid, "letters are invalid");
		ExpectEq (view.status, "Enter a number.", "invalid status");
		ExpectEq (view.angle, kept, "invalid edit leaves the angle");

		Expect (model.EditDms ("10", "-1", "0") == GHTrigResult::Invalid, "negative minutes");
		ExpectEq (view.status, "Minutes and seconds cannot be negative.", "negative minutes status");
		Expect (model.EditRatio ("0", "0") == GHTrigResult::Invalid, "zero ratio");
		ExpectEq (view.status, "Rise and run cannot both be zero.", "zero ratio status");

		Expect (model.EditHeight ("1000") == GHTrigResult::Ok, "height is the given side again");
		Expect (model.EditRatio ("0", "1") == GHTrigResult::Ok, "flat ratio");
		ExpectEq (view.percentage, "0", "flat percentage field");
		ExpectEq (view.status, "Height must be zero when the rise is zero.", "remembered height no longer fits");
		Expect (model.EditHeight ("0") == GHTrigResult::Ok, "zero height on a flat ratio");
		ExpectEq (view.height, "0", "flat height");

		Expect (model.EditDecimal ("14,5") == GHTrigResult::Ok, "comma decimal");
		ExpectEq (view.angle, "14.5", "comma accepted as a decimal point");
	}

	if (gFailures != 0) {
		std::cerr << gFailures << " failed\n";
		return 1;
	}
	std::cout << "GH Trigonometry conversions passed\n";
	return 0;
}
