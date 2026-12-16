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
	Expect (list.stages.size () == 5, "five stages");
	Expect (list.stages[0].name == "Design", "design first");
	Expect (list.stages[4].name == "Wind", "wind stage");
	Expect (list.columns.size () == 4 && list.columns[2] == "Signed by" && list.columns[3] == "When", "tabular columns");
	Expect (!list.stages[0].items[0].done, "starts unchecked");
	Expect (list.stages[0].items.back ().done && list.stages[0].items.back ().by == "PH Patrick Harding", "example row shows a signed check");
	Expect (list.stages[0].items.back ().when == "9 Dec 2026, 9:00 am", "example row shows when it was ticked");

	Expect (ToggleItem (list, 0, 0, "PH", "9 Dec 2026, 9:43 am"), "toggle on");
	Expect (list.stages[0].items[0].done && list.stages[0].items[0].by == "PH" && list.stages[0].items[0].when == "9 Dec 2026, 9:43 am", "initials and time attached");
	list.notes = "Flood overlay checked with the client.";
	const std::string saved = SaveChecklist (list);
	Checklist again;
	Expect (LoadChecklist (saved, again, error), error.c_str ());
	Expect (again.notes == list.notes, "notes survive a save");
	Expect (again.stages[0].items[0].done && again.stages[0].items[0].by == "PH" && again.stages[0].items[0].when == "9 Dec 2026, 9:43 am", "check and time survive a save");
	Expect (again.stages[4].items[2].id == "n3-wind" && again.stages[4].items[2].hides.size () == 1, "conditional fields survive a save");
	Expect (again.stages[4].items[3].showWhen == "n3-wind", "showWhen survives a save");

	const CheckStage& wind = list.stages[4];
	Expect (ItemShown (list, wind.items[0]) && ItemShown (list, wind.items[1]), "N2 rows show while N3 is clear");
	Expect (ItemShown (list, wind.items[2]) && !ItemShown (list, wind.items[3]), "N3 sub-check stays hidden until N3 is ticked");
	Expect (ToggleItem (list, 4, 2, "PH", "9 Dec 2026, 9:43 am"), "tick N3");
	Expect (!ItemShown (list, wind.items[0]) && !ItemShown (list, wind.items[1]), "ticked N3 hides the N2 checks");
	Expect (ItemShown (list, wind.items[3]), "ticked N3 shows its sub-check");
	Expect (ToggleItem (again, 0, 0, "PH", "unused"), "toggle off");
	Expect (!again.stages[0].items[0].done && again.stages[0].items[0].by.empty () && again.stages[0].items[0].when.empty (), "initials and time cleared");
	Expect (!ToggleItem (again, 9, 0, "PH", "unused"), "bad stage");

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
