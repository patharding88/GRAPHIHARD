#include "GHCheck.hpp"
#include "GhJson.hpp"

#include <cctype>

namespace
{

const char kDefaultCheck[] = R"JSON({
  "template": "House documentation",
  "notes": "",
  "columns": ["Check", "Item", "Signed by", "When"],
  "stages": [
    {
      "name": "Design",
      "items": [
        { "text": "Site survey and reduced levels confirmed", "done": false, "by": "" },
        { "text": "Planning overlays for the lot confirmed", "done": false, "by": "" },
        { "text": "Floor level set against flood and drainage advice", "done": false, "by": "" },
        { "text": "Room layout agreed with the client", "done": false, "by": "" },
        { "text": "Example row, ticked so the table shows the signed-by column", "done": true, "by": "PH Patrick Harding", "when": "9 Dec 2026, 9:00 am" }
      ]
    },
    {
      "name": "Documentation",
      "items": [
        { "text": "Plans, elevations and sections at the lodgement scale", "done": false, "by": "" },
        { "text": "Site plan with setbacks, north point and the driveway", "done": false, "by": "" },
        { "text": "Bracing, tie-down and slab or footing notes on the drawings", "done": false, "by": "" },
        { "text": "Energy efficiency notes for the climate zone", "done": false, "by": "" },
        { "text": "Wet area and waterproofing notes", "done": false, "by": "" }
      ]
    },
    {
      "name": "Lodgement",
      "items": [
        { "text": "Application forms and the owner's consent", "done": false, "by": "" },
        { "text": "Planning scheme overlays checked against the drawings", "done": false, "by": "" },
        { "text": "QDC design and siting checked for the lot size", "done": false, "by": "" },
        { "text": "NCC and Housing Provisions items noted on the drawings", "done": false, "by": "" }
      ]
    },
    {
      "name": "Construction",
      "items": [
        { "text": "Hold points for the slab, the frame and the waterproofing", "done": false, "by": "" },
        { "text": "Variations written down before the work changes", "done": false, "by": "" },
        { "text": "Final measure against the approved drawings", "done": false, "by": "" }
      ]
    },
    {
      "name": "Wind",
      "items": [
        { "id": "n2-wind", "text": "N2 wind classification", "done": false, "by": "" },
        { "id": "n2-tie", "text": "N2 tie-down", "done": false, "by": "", "hideWhen": "n3-wind" },
        { "id": "n3-wind", "text": "N3 wind classification", "done": false, "by": "", "hides": ["n2-wind"] },
        { "id": "n3-tie", "text": "N3 tie-down", "done": false, "by": "", "showWhen": "n3-wind" }
      ]
    }
  ]
}
)JSON";

} // namespace

const char kDefaultCoordination[] = R"JSON({
  "template": "Coordination",
  "notes": "",
  "columns": ["Check", "Item", "Signed by", "When"],
  "stages": [
    {
      "name": "Incoming",
      "items": [
        { "text": "Consultant models received and the date noted", "done": false, "by": "" },
        { "text": "Clashes looked at before the drawings are issued", "done": false, "by": "" }
      ]
    },
    {
      "name": "Outgoing",
      "items": [
        { "text": "Issue set named and the revision recorded", "done": false, "by": "" },
        { "text": "Transmittal sent to the consultants on the list", "done": false, "by": "" }
      ]
    }
  ]
}
)JSON";

const char* DefaultChecklistJson ()
{
	return kDefaultCheck;
}

const char* DefaultCoordinationJson ()
{
	return kDefaultCoordination;
}

std::string InitialsOf (const std::string& name)
{
	std::string out;
	bool word = true;
	for (unsigned char c : name) {
		if (c == ' ' || c == '\t' || c == '.' || c == '_' || c == '-') {
			word = true;
			continue;
		}
		if (word && std::isalnum (c)) {
			out.push_back (static_cast<char> (std::toupper (c)));
			word = false;
			if (out.size () == 3)
				break;
		}
	}
	if (out.empty ())
		out = "?";
	return out;
}

std::string SignedBy (const std::string& name)
{
	const std::string initials = InitialsOf (name);
	if (name.empty ())
		return initials;
	return initials + " " + name;
}

bool LoadChecklist (const std::string& json, Checklist& out, std::string& error)
{
	out = Checklist ();
	GhValue root;
	if (!GhParse (json, root, error))
		return false;
	if (root.kind != GhValue::Object) {
		error = "The checklist file must be a JSON object.";
		return false;
	}
	out.templateName = root.Text ("template");
	out.notes = root.Text ("notes");
	for (const GhValue& column : root.List ("columns")) {
		if (column.kind == GhValue::String && !column.s.empty ())
			out.columns.push_back (column.s);
	}
	for (const GhValue& s : root.List ("stages")) {
		if (s.kind != GhValue::Object) {
			error = "A stage must be an object.";
			return false;
		}
		CheckStage stage;
		stage.name = s.Text ("name");
		if (stage.name.empty ()) {
			error = "A stage is missing its name.";
			return false;
		}
		for (const GhValue& item : s.List ("items")) {
			if (item.kind != GhValue::Object) {
				error = "A check item must be an object.";
				return false;
			}
			CheckItem row;
			row.id = item.Text ("id");
			row.text = item.Text ("text");
			row.done = item.Flag ("done", false);
			row.by = item.Text ("by");
			row.when = item.Text ("when");
			row.showWhen = item.Text ("showWhen");
			row.hideWhen = item.Text ("hideWhen");
			for (const GhValue& hide : item.List ("hides")) {
				if (hide.kind == GhValue::String && !hide.s.empty ())
					row.hides.push_back (hide.s);
			}
			if (row.text.empty ()) {
				error = "A check item is missing its text.";
				return false;
			}
			stage.items.push_back (row);
		}
		out.stages.push_back (stage);
	}
	if (out.stages.empty ()) {
		error = "The checklist has no stages.";
		return false;
	}
	return true;
}

std::string SaveChecklist (const Checklist& list)
{
	GhValue root;
	root.kind = GhValue::Object;
	GhValue name;
	name.kind = GhValue::String;
	name.s = list.templateName;
	root.o.emplace_back ("template", name);
	GhValue notes;
	notes.kind = GhValue::String;
	notes.s = list.notes;
	root.o.emplace_back ("notes", notes);
	if (!list.columns.empty ()) {
		GhValue columns;
		columns.kind = GhValue::Array;
		for (const std::string& column : list.columns) {
			GhValue cell;
			cell.kind = GhValue::String;
			cell.s = column;
			columns.a.push_back (cell);
		}
		root.o.emplace_back ("columns", columns);
	}
	GhValue stages;
	stages.kind = GhValue::Array;
	for (const CheckStage& stage : list.stages) {
		GhValue s;
		s.kind = GhValue::Object;
		GhValue sn;
		sn.kind = GhValue::String;
		sn.s = stage.name;
		s.o.emplace_back ("name", sn);
		GhValue items;
		items.kind = GhValue::Array;
		for (const CheckItem& item : stage.items) {
			GhValue row;
			row.kind = GhValue::Object;
			if (!item.id.empty ()) {
				GhValue id;
				id.kind = GhValue::String;
				id.s = item.id;
				row.o.emplace_back ("id", id);
			}
			GhValue text;
			text.kind = GhValue::String;
			text.s = item.text;
			GhValue done;
			done.kind = GhValue::Bool;
			done.b = item.done;
			GhValue by;
			by.kind = GhValue::String;
			by.s = item.by;
			row.o.emplace_back ("text", text);
			row.o.emplace_back ("done", done);
			row.o.emplace_back ("by", by);
			if (!item.when.empty ()) {
				GhValue when;
				when.kind = GhValue::String;
				when.s = item.when;
				row.o.emplace_back ("when", when);
			}
			if (!item.showWhen.empty ()) {
				GhValue showWhen;
				showWhen.kind = GhValue::String;
				showWhen.s = item.showWhen;
				row.o.emplace_back ("showWhen", showWhen);
			}
			if (!item.hideWhen.empty ()) {
				GhValue hideWhen;
				hideWhen.kind = GhValue::String;
				hideWhen.s = item.hideWhen;
				row.o.emplace_back ("hideWhen", hideWhen);
			}
			if (!item.hides.empty ()) {
				GhValue hides;
				hides.kind = GhValue::Array;
				for (const std::string& hide : item.hides) {
					GhValue cell;
					cell.kind = GhValue::String;
					cell.s = hide;
					hides.a.push_back (cell);
				}
				row.o.emplace_back ("hides", hides);
			}
			items.a.push_back (row);
		}
		s.o.emplace_back ("items", items);
		stages.a.push_back (s);
	}
	root.o.emplace_back ("stages", stages);
	return GhWrite (root);
}

namespace
{

bool IdIsDone (const Checklist& list, const std::string& id)
{
	if (id.empty ())
		return false;
	for (const CheckStage& stage : list.stages) {
		for (const CheckItem& item : stage.items) {
			if (item.id == id && item.done)
				return true;
		}
	}
	return false;
}

} // namespace

bool ItemShown (const Checklist& list, const CheckItem& item)
{
	if (!item.showWhen.empty () && !IdIsDone (list, item.showWhen))
		return false;
	if (!item.hideWhen.empty () && IdIsDone (list, item.hideWhen))
		return false;
	if (!item.id.empty ()) {
		for (const CheckStage& stage : list.stages) {
			for (const CheckItem& other : stage.items) {
				if (!other.done)
					continue;
				for (const std::string& hide : other.hides) {
					if (hide == item.id)
						return false;
				}
			}
		}
	}
	return true;
}

bool ToggleItem (Checklist& list, int stage, int item, const std::string& initials, const std::string& when)
{
	if (stage < 0 || item < 0 || stage >= static_cast<int> (list.stages.size ()))
		return false;
	CheckStage& s = list.stages[static_cast<size_t> (stage)];
	if (item >= static_cast<int> (s.items.size ()))
		return false;
	CheckItem& row = s.items[static_cast<size_t> (item)];
	if (row.done) {
		row.done = false;
		row.by.clear ();
		row.when.clear ();
	} else {
		row.done = true;
		row.by = initials.empty () ? InitialsOf ("?") : initials;
		row.when = when;
	}
	return true;
}
