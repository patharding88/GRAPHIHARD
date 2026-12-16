#include "GHMaps.hpp"

#include <cctype>

std::string PercentEncode (const std::string& text)
{
	std::string out;
	out.reserve (text.size () * 3);
	for (unsigned char c : text) {
		if (std::isalnum (c) || c == '-' || c == '_' || c == '.' || c == '~')
			out.push_back (static_cast<char> (c));
		else {
			static const char* hex = "0123456789ABCDEF";
			out.push_back ('%');
			out.push_back (hex[c >> 4]);
			out.push_back (hex[c & 0x0F]);
		}
	}
	return out;
}

MapSet MapsFor (const std::string& query)
{
	MapSet maps;
	std::string q = query;
	while (!q.empty () && std::isspace (static_cast<unsigned char> (q.front ())))
		q.erase (q.begin ());
	while (!q.empty () && std::isspace (static_cast<unsigned char> (q.back ())))
		q.pop_back ();
	if (q.empty ()) {
		maps.google = "https://www.google.com/maps";
		maps.nearmap = "https://apps.nearmap.com/maps/";
		maps.qld = "https://qldglobe.information.qld.gov.au/";
		return maps;
	}
	const std::string enc = PercentEncode (q);
	maps.google = "https://www.google.com/maps/search/?api=1&query=" + enc;
	maps.nearmap = "https://apps.nearmap.com/maps/#/search?q=" + enc;
	maps.qld = "https://qldglobe.information.qld.gov.au/#search=" + enc;
	return maps;
}
