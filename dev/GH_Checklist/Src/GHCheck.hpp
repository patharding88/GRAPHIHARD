#pragma once

#include <string>
#include <vector>

struct CheckItem
{
	std::string id;
	std::string text;
	bool done = false;
	std::string by;
	std::string when;
	std::string showWhen;
	std::string hideWhen;
	std::vector<std::string> hides;
};

struct CheckStage
{
	std::string name;
	std::vector<CheckItem> items;
};

struct Checklist
{
	std::string templateName;
	std::string notes;
	std::vector<std::string> columns;
	std::vector<CheckStage> stages;
};

bool LoadChecklist (const std::string& json, Checklist& out, std::string& error);
std::string SaveChecklist (const Checklist& list);
bool ToggleItem (Checklist& list, int stage, int item, const std::string& initials, const std::string& when);
bool ItemShown (const Checklist& list, const CheckItem& item);
std::string InitialsOf (const std::string& name);
std::string SignedBy (const std::string& name);
const char* DefaultChecklistJson ();
const char* DefaultCoordinationJson ();
