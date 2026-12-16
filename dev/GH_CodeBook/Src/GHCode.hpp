#pragma once

#include <string>
#include <vector>

struct CodePart
{
	std::string code;
	std::string title;
	std::string url;
};

struct CodeVolume
{
	std::string name;
	std::string url;
	std::vector<CodePart> parts;
};

bool LoadCodeBook (const std::string& json, std::vector<CodeVolume>& out, std::string& error);
std::string SaveCodeBook (const std::vector<CodeVolume>& volumes);
const char* DefaultCodeBookJson ();
