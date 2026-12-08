#include "GHScheme.hpp"
#include "GhJson.hpp"

namespace
{

const char kDefaultScheme[] = R"JSON({
  "categories": [
    {
      "name": "QDC",
      "groups": [
        {
          "name": "Mandatory",
          "items": [
            {
              "name": "MP 1.1",
              "title": "Design and siting for single detached housing on lots 450 m2 and over",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "MP 1.2",
              "title": "Design and siting for single detached housing on lots under 450 m2",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "MP 1.3",
              "title": "Design and siting for duplex housing",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "MP 1.4",
              "title": "Building over or near relevant infrastructure",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "MP 4.1",
              "title": "Sustainable buildings",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "MP 4.4",
              "title": "Buildings in a transport noise corridor",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            }
          ]
        }
      ]
    },
    {
      "name": "Planning",
      "groups": [
        {
          "name": "State",
          "items": [
            {
              "name": "Planning framework",
              "title": "Queensland planning framework",
              "url": "https://planning.statedevelopment.qld.gov.au/planning-framework"
            },
            {
              "name": "Local planning",
              "title": "How a local planning scheme is made and changed",
              "url": "https://planning.statedevelopment.qld.gov.au/planning-framework/plan-making/local-planning"
            }
          ]
        }
      ]
    }
  ]
}
)JSON";

} // namespace

const char* DefaultSchemeJson ()
{
	return kDefaultScheme;
}

bool LoadScheme (const std::string& json, std::vector<SchemeCategory>& out, std::string& error)
{
	out.clear ();
	GhValue root;
	if (!GhParse (json, root, error))
		return false;
	if (root.kind != GhValue::Object) {
		error = "The planning scheme file must be a JSON object.";
		return false;
	}
	const std::vector<GhValue>& cats = root.List ("categories");
	if (cats.empty ()) {
		error = "The planning scheme file has no categories.";
		return false;
	}
	for (const GhValue& c : cats) {
		if (c.kind != GhValue::Object) {
			error = "A category must be an object.";
			return false;
		}
		SchemeCategory cat;
		cat.name = c.Text ("name");
		if (cat.name.empty ()) {
			error = "A category is missing its name.";
			return false;
		}
		for (const GhValue& g : c.List ("groups")) {
			if (g.kind != GhValue::Object) {
				error = "A group must be an object.";
				return false;
			}
			SchemeGroup group;
			group.name = g.Text ("name");
			if (group.name.empty ()) {
				error = "A group is missing its name.";
				return false;
			}
			for (const GhValue& item : g.List ("items")) {
				if (item.kind != GhValue::Object) {
					error = "A link must be an object.";
					return false;
				}
				SchemeLink link;
				link.name = item.Text ("name");
				link.title = item.Text ("title");
				link.url = item.Text ("url");
				if (link.name.empty () || link.url.empty ()) {
					error = "A link needs a name and a url.";
					return false;
				}
				group.items.push_back (link);
			}
			cat.groups.push_back (group);
		}
		out.push_back (cat);
	}
	return true;
}
