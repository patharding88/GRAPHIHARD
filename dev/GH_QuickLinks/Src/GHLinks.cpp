#include "GHLinks.hpp"
#include "GhJson.hpp"

#include <cctype>

namespace
{

const char kDefaultLinks[] = R"JSON({
  "buttons": [
    { "mark": "P", "name": "Queensland planning", "url": "https://planning.statedevelopment.qld.gov.au/" },
    { "mark": "Q", "name": "Queensland Development Code", "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code" },
    { "mark": "N", "name": "National Construction Code", "url": "https://ncc.abcb.gov.au/" },
    { "mark": "G", "name": "Google Maps", "url": "https://www.google.com/maps" },
    { "mark": "M", "name": "Queensland Globe", "url": "https://qldglobe.information.qld.gov.au/" },
    { "mark": "A", "name": "ABCB", "url": "https://www.abcb.gov.au/" }
  ]
}
)JSON";

std::string FirstCharacter (const std::string& name)
{
	if (name.empty ())
		return "?";
	const unsigned char c = static_cast<unsigned char> (name[0]);
	size_t n = 1;
	if ((c & 0x80) == 0) n = 1;
	else if ((c & 0xE0) == 0xC0) n = 2;
	else if ((c & 0xF0) == 0xE0) n = 3;
	else if ((c & 0xF8) == 0xF0) n = 4;
	if (n > name.size ())
		n = 1;
	std::string face = name.substr (0, n);
	if (n == 1 && std::isalpha (c))
		face[0] = static_cast<char> (std::toupper (c));
	return face;
}

} // namespace

const char* DefaultQuickLinksJson ()
{
	return kDefaultLinks;
}

std::string ButtonFace (const QuickButton& button)
{
	if (!button.mark.empty ())
		return button.mark;
	return FirstCharacter (button.name);
}

bool LoadQuickLinks (const std::string& json, std::vector<QuickButton>& out, std::string& error)
{
	out.clear ();
	GhValue root;
	if (!GhParse (json, root, error))
		return false;
	if (root.kind != GhValue::Object) {
		error = "The quick links file must be a JSON object.";
		return false;
	}
	for (const GhValue& b : root.List ("buttons")) {
		if (b.kind != GhValue::Object) {
			error = "A button must be an object.";
			return false;
		}
		QuickButton button;
		button.mark = b.Text ("mark");
		button.name = b.Text ("name");
		button.url = b.Text ("url");
		if (button.name.empty () || button.url.empty ()) {
			error = "A button needs a name and a url.";
			return false;
		}
		out.push_back (button);
	}
	if (out.empty ()) {
		error = "The quick links file has no buttons.";
		return false;
	}
	return true;
}

std::string SaveQuickLinks (const std::vector<QuickButton>& buttons)
{
	GhValue root;
	root.kind = GhValue::Object;
	GhValue list;
	list.kind = GhValue::Array;
	for (const QuickButton& button : buttons) {
		GhValue row;
		row.kind = GhValue::Object;
		GhValue mark; mark.kind = GhValue::String; mark.s = button.mark;
		GhValue name; name.kind = GhValue::String; name.s = button.name;
		GhValue url; url.kind = GhValue::String; url.s = button.url;
		row.o.emplace_back ("mark", mark);
		row.o.emplace_back ("name", name);
		row.o.emplace_back ("url", url);
		list.a.push_back (row);
	}
	root.o.emplace_back ("buttons", list);
	return GhWrite (root);
}
