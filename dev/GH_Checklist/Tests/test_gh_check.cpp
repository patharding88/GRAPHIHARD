#include "../Src/GHCheck.hpp"

#include <iostream>
#include <string>

static int fails = 0;

static void Expect (bool ok, const char* message)
{
	if (!ok) {
		std::cerr << message << "\n";
		++fails;
	}
}

int main ()
{
	Expect (InitialsOf ("Patrick Harding") == "PH", "two initials");
	Expect (InitialsOf ("graphisoft") == "G", "one word");
	Expect (InitialsOf ("a b c d") == "ABC", "three initials at most");
	Expect (SignedBy ("Patrick Harding") == "PH Patrick Harding", "full username after the initials");
	Expect (SignedBy ("Patrick") == "P Patrick", "one initial still keeps the full name");

	Checklist list;
	std::string error;
	Expect (LoadChecklist (DefaultChecklistJson (), list, error), error.c_str ());
	Expect (list.stages.size () == 4, "four stages");
	Expect (list.stages[0].name == "Design", "design first");
	Expect (list.columns.size () == 3 && list.columns[2] == "Signed by", "tabular columns");
	Expect (!list.stages[0].items[0].done, "starts unchecked");
	Expect (list.stages[0].items.back ().done && list.stages[0].items.back ().by == "PH Patrick Harding", "example row shows a signed check");

	Expect (ToggleItem (list, 0, 0, "PH"), "toggle on");
	Expect (list.stages[0].items[0].done && list.stages[0].items[0].by == "PH", "initials attached");
	list.notes = "Flood overlay checked with the client.";
	const std::string saved = SaveChecklist (list);
	Checklist again;
	Expect (LoadChecklist (saved, again, error), error.c_str ());
	Expect (again.notes == list.notes, "notes survive a save");
	Expect (again.stages[0].items[0].done && again.stages[0].items[0].by == "PH", "check survives a save");
	Expect (ToggleItem (again, 0, 0, "PH"), "toggle off");
	Expect (!again.stages[0].items[0].done && again.stages[0].items[0].by.empty (), "initials cleared");
	Expect (!ToggleItem (again, 9, 0, "PH"), "bad stage");

	Checklist extra;
	Expect (LoadChecklist (DefaultCoordinationJson (), extra, error), error.c_str ());
	Expect (extra.stages.size () == 2 && extra.stages[0].name == "Incoming", "second template");

	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "GH Checklist list passed\n";
	return 0;
}
