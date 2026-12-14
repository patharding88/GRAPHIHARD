#include "GHCode.hpp"
#include "GhJson.hpp"

namespace
{

const char kDefaultCode[] = R"JSON({
  "volumes": [
    {
      "name": "NCC 2022 Volume One",
      "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one",
      "parts": [
        { "code": "Section A", "title": "Governing requirements", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/a-governing-requirements" },
        { "code": "Section B", "title": "Structure", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/b-structure" },
        { "code": "Section C", "title": "Fire resistance", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/c-fire-resistance" },
        { "code": "Section D", "title": "Access and egress", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/d-access-and-egress" },
        { "code": "Section E", "title": "Services and equipment", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/e-services-and-equipment" },
        { "code": "Section F", "title": "Health and amenity", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/f-health-and-amenity" },
        { "code": "Section G", "title": "Ancillary provisions", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/g-ancillary-provisions" },
        { "code": "Section I", "title": "Special use buildings", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/i-special-use-buildings" },
        { "code": "Section J", "title": "Energy efficiency", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-one/j-energy-efficiency" }
      ]
    },
    {
      "name": "NCC 2022 Volume Two",
      "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-two",
      "parts": [
        { "code": "Housing Provisions", "title": "Class 1 and 10 buildings, called up by Volume Two", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions" }
      ]
    },
    {
      "name": "ABCB Housing Provisions 2022",
      "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions",
      "parts": [
        { "code": "Part 2", "title": "Structure", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/2-structure" },
        { "code": "Part 3", "title": "Site preparation", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/3-site-preparation" },
        { "code": "Part 4", "title": "Footings and slabs", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/4-footings-and-slabs" },
        { "code": "Part 5", "title": "Masonry", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/5-masonry" },
        { "code": "Part 6", "title": "Framing", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/6-framing" },
        { "code": "Part 7", "title": "Roof and wall cladding", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/7-roof-and-wall-cladding" },
        { "code": "Part 8", "title": "Glazing", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/8-glazing" },
        { "code": "Part 9", "title": "Fire safety", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/9-fire-safety" },
        { "code": "Part 10", "title": "Health and amenity", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/10-health-and-amenity" },
        { "code": "Part 11", "title": "Safe movement and access", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/11-safe-movement-and-access" },
        { "code": "Part 12", "title": "Ancillary provisions", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/12-ancillary-provisions" },
        { "code": "Part 13", "title": "Energy efficiency", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/housing-provisions/13-energy-efficiency" }
      ]
    },
    {
      "name": "NCC 2022 Volume Three",
      "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three",
      "parts": [
        { "code": "Section A", "title": "Governing requirements", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three/a-governing-requirements" },
        { "code": "Section B", "title": "Water services", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three/b-water-services" },
        { "code": "Section C", "title": "Sanitary plumbing and drainage systems", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three/c-sanitary-plumbing-and-drainage-systems" },
        { "code": "Section D", "title": "Excessive noise", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three/d-excessive-noise" },
        { "code": "Section E", "title": "Facilities", "url": "https://ncc.abcb.gov.au/editions/ncc-2022/adopted/volume-three/e-facilities" }
      ]
    }
  ]
}
)JSON";

} // namespace

const char* DefaultCodeBookJson ()
{
	return kDefaultCode;
}

bool LoadCodeBook (const std::string& json, std::vector<CodeVolume>& out, std::string& error)
{
	out.clear ();
	GhValue root;
	if (!GhParse (json, root, error))
		return false;
	if (root.kind != GhValue::Object) {
		error = "The code book file must be a JSON object.";
		return false;
	}
	const std::vector<GhValue>& volumes = root.List ("volumes");
	if (volumes.empty ()) {
		error = "The code book file has no volumes.";
		return false;
	}
	for (const GhValue& v : volumes) {
		if (v.kind != GhValue::Object) {
			error = "A volume must be an object.";
			return false;
		}
		CodeVolume volume;
		volume.name = v.Text ("name");
		volume.url = v.Text ("url");
		if (volume.name.empty ()) {
			error = "A volume is missing its name.";
			return false;
		}
		for (const GhValue& p : v.List ("parts")) {
			if (p.kind != GhValue::Object) {
				error = "A part must be an object.";
				return false;
			}
			CodePart part;
			part.code = p.Text ("code");
			part.title = p.Text ("title");
			part.url = p.Text ("url");
			if (part.code.empty () || part.url.empty ()) {
				error = "A part needs a code and a url.";
				return false;
			}
			volume.parts.push_back (part);
		}
		out.push_back (volume);
	}
	return true;
}

std::string SaveCodeBook (const std::vector<CodeVolume>& volumes)
{
	GhValue root;
	root.kind = GhValue::Object;
	GhValue list;
	list.kind = GhValue::Array;
	for (const CodeVolume& volume : volumes) {
		GhValue row;
		row.kind = GhValue::Object;
		GhValue name; name.kind = GhValue::String; name.s = volume.name;
		GhValue url; url.kind = GhValue::String; url.s = volume.url;
		row.o.emplace_back ("name", name);
		row.o.emplace_back ("url", url);
		GhValue parts;
		parts.kind = GhValue::Array;
		for (const CodePart& part : volume.parts) {
			GhValue p;
			p.kind = GhValue::Object;
			GhValue code; code.kind = GhValue::String; code.s = part.code;
			GhValue title; title.kind = GhValue::String; title.s = part.title;
			GhValue purl; purl.kind = GhValue::String; purl.s = part.url;
			p.o.emplace_back ("code", code);
			p.o.emplace_back ("title", title);
			p.o.emplace_back ("url", purl);
			parts.a.push_back (p);
		}
		row.o.emplace_back ("parts", parts);
		list.a.push_back (row);
	}
	root.o.emplace_back ("volumes", list);
	return GhWrite (root);
}
