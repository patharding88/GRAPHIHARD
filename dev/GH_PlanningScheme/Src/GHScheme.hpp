#pragma once

#include <string>
#include <vector>

struct SchemeLink
{
	std::string name;
	std::string title;
	std::string url;
};

struct SchemeGroup
{
	std::string name;
	std::vector<SchemeLink> items;
};

struct SchemeCategory
{
	std::string name;
	std::vector<SchemeGroup> groups;
};

bool LoadScheme (const std::string& json, std::vector<SchemeCategory>& out, std::string& error);
std::string SaveScheme (const std::vector<SchemeCategory>& categories);
const char* DefaultSchemeJson ();
