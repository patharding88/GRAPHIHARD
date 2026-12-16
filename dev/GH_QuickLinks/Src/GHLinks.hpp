#pragma once

#include <string>
#include <vector>

struct QuickButton
{
	std::string mark;
	std::string name;
	std::string url;
};

bool LoadQuickLinks (const std::string& json, std::vector<QuickButton>& out, std::string& error);
std::string SaveQuickLinks (const std::vector<QuickButton>& buttons);
std::string ButtonFace (const QuickButton& button);
const char* DefaultQuickLinksJson ();
