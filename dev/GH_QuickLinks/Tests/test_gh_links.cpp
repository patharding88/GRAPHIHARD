#include "../Src/GHLinks.hpp"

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
	std::vector<QuickButton> buttons;
	std::string error;
	Expect (LoadQuickLinks (DefaultQuickLinksJson (), buttons, error), error.c_str ());
	Expect (buttons.size () == 6, "six starter buttons");
	Expect (ButtonFace (buttons[0]) == "P", "mark is the face");
	QuickButton plain;
	plain.name = "survey";
	plain.url = "https://example.com";
	Expect (ButtonFace (plain) == "S", "first letter when the mark is empty");
	QuickButton emoji;
	emoji.mark = "\xF0\x9F\x97\xBA";
	emoji.name = "Map";
	emoji.url = "https://example.com";
	Expect (ButtonFace (emoji) == emoji.mark, "emoji mark is kept");
	Expect (!LoadQuickLinks ("{\"buttons\":[]}", buttons, error), "empty list rejected");
	if (fails) {
		std::cerr << fails << " failed\n";
		return 1;
	}
	std::cout << "GH Quick Links list passed\n";
	return 0;
}
