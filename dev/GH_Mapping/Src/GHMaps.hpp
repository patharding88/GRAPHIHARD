#pragma once

#include <string>

struct MapSet
{
	std::string google;
	std::string nearmap;
	std::string qld;
};

std::string PercentEncode (const std::string& text);
MapSet MapsFor (const std::string& query);
