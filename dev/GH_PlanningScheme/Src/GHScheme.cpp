#include "GHScheme.hpp"
#include "GhJson.hpp"

namespace
{

const char kDefaultScheme[] =
R"JSON(
{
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
              "url": "https://www.housing.qld.gov.au/__data/assets/pdf_file/0021/92712/queensland-housing-code-01092026.pdf"
            },
            {
              "name": "MP 1.2",
              "title": "Design and siting for single detached housing on lots under 450 m2",
              "url": "https://www.housing.qld.gov.au/__data/assets/pdf_file/0021/92712/queensland-housing-code-01092026.pdf"
            },
            {
              "name": "MP 1.3",
              "title": "Design and siting for duplex housing",
              "url": "https://www.housing.qld.gov.au/__data/assets/pdf_file/0014/4307/mp1-3.pdf"
            },
            {
              "name": "MP 1.4",
              "title": "Building over or near relevant infrastructure",
              "url": "https://www.housing.qld.gov.au/__data/assets/pdf_file/0019/4807/qdcmp1.4buildingoverornearrelevantinfrastructurenov2013.pdf"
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
      "name": "Queensland",
      "groups": [
        {
          "name": "Mapping",
          "items": [
            {
              "name": "Build over infrastructure",
              "title": "01 MAP. Refers to MP 1.4",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code"
            },
            {
              "name": "Dial Before You Dig",
              "title": "01 MAP",
              "url": "https://www.byda.com.au/"
            },
            {
              "name": "Google Maps",
              "title": "01 MAP",
              "url": "https://www.google.com/maps"
            },
            {
              "name": "QLD Globe",
              "title": "01 MAP",
              "url": "https://qldglobe.information.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Notes",
          "items": [
            {
              "name": "QLD Pool Safety",
              "title": "01 NOTES",
              "url": "https://www.qld.gov.au/housing/buying-owning-home/pool-safety"
            }
          ]
        },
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
    },
    {
      "name": "Councils",
      "groups": [
        {
          "name": "Brisbane (BCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.brisbane.qld.gov.au/"
            },
            {
              "name": "Brisbane City ePlan",
              "title": "01 MAP. Unlikely to work for very new estates",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning"
            },
            {
              "name": "BCC Dual Occupancy",
              "title": "02 PLAN",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning"
            },
            {
              "name": "BCC Dwelling House Code",
              "title": "02 PLAN. Lots over 450sqm",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning"
            },
            {
              "name": "BCC Small Lot Code",
              "title": "02 PLAN. Lots under 450sqm",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning"
            },
            {
              "name": "BCC Driveway Fact Sheet",
              "title": "05 DRIVEWAY. Point 5 regarding max driveway width for small lots",
              "url": "https://www.brisbane.qld.gov.au/laws-and-permits/licences-permits-regulations/apply-for-a-driveway-permit/residential-driveway-permit"
            },
            {
              "name": "BSD-2021 Kerb Profiles",
              "title": "05 DRIVEWAY. Brisbane standard drawings, 2000 series",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "BSD-2022 Vehicle Crossing",
              "title": "05 DRIVEWAY. See the fact sheet for a small lot driveway",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "BSD-2023 Grid Crossing",
              "title": "05 DRIVEWAY. Kerb riser, kerb ramp and grid crossing",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "BSD-2024 Grades 3.75m",
              "title": "05 DRIVEWAY. See the fact sheet for a small lot driveway",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "BSD-2025 Grades 4.25m",
              "title": "05 DRIVEWAY. See the fact sheet for a small lot driveway",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "Kerb Adaptor Detail",
              "title": "06 STORMWATER",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "Surface Drainage",
              "title": "06 STORMWATER. A rubble pit is not a lawful point of discharge",
              "url": "https://www.brisbane.qld.gov.au/building-and-planning/supporting-documents-and-online-tools/planning-guidelines/brisbane-standard-drawings"
            },
            {
              "name": "Traditional Character Guide",
              "title": "07 TIPS",
              "url": "https://www.brisbane.qld.gov.au/content/dam/brisbanecitycouncil/corpwebsite/building-and-planning/documents/traditional-housing-alterations-and-extensions-design-guide.pdf"
            }
          ]
        },
        {
          "name": "Moreton Bay (MBRC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.moretonbay.qld.gov.au/"
            },
            {
              "name": "Flood check",
              "title": "01 MAP. 06/2014. E-mapping for a flood check property report",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "My Property Lookup",
              "title": "01 MAP. Unlikely to work for very new estates",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes/My-Property-Look-Up"
            },
            {
              "name": "E-SCHEME Version 7",
              "title": "02 PLAN. 01/2016. Contains the planning schemes in this list",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "9.4.3 Site earthworks code",
              "title": "03 SCHEME. 06/2014",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "Flood, Overland, Coastal",
              "title": "03 SCHEME. 06/2014. Flood, overland flow and coastal areas",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "Landslide",
              "title": "03 SCHEME. 06/2014. Landslide hazard areas",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "9.3 Dwelling House Codes",
              "title": "04 SETBACKS. 06/2014",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes/MBRC/Info-Sheets/Dwelling-House"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY. Refer to 14.1 driveway crossover and driveway",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Building/Building-And-Structure-Types/Residential-Driveway"
            },
            {
              "name": "Driveway Info-Site",
              "title": "05 DRIVEWAY",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Building/Building-And-Structure-Types/Residential-Driveway"
            },
            {
              "name": "RS-049",
              "title": "05 DRIVEWAY. 01/2019. Low density vehicle crossing 1 of 2",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Standard-Drawings/MBRC-Contemporary-Standard-Design-Drawings"
            },
            {
              "name": "RS-050",
              "title": "05 DRIVEWAY. 10/2017. Low density vehicle crossing 2 of 2",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Standard-Drawings/MBRC-Contemporary-Standard-Design-Drawings"
            },
            {
              "name": "RS-056",
              "title": "05 DRIVEWAY. 06/2014. Rural vehicle crossing",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Standard-Drawings/MBRC-Contemporary-Standard-Design-Drawings"
            },
            {
              "name": "SW Fact sheet",
              "title": "06 STORMWATER. 06/2014. Stormwater and rubble pits for domestic buildings",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "Pool Backwash Fact Sheet",
              "title": "07 POOL. 06/2014. Backwash pit in non-sewered areas",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            },
            {
              "name": "Pool Backwash Fact Sheet 2",
              "title": "07 POOL. 06/2014. Backwash connection in sewered areas",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes"
            }
          ]
        },
        {
          "name": "Sunshine Coast (SCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.sunshinecoast.qld.gov.au/"
            },
)JSON"
R"JSON(
            {
              "name": "Development.i Interactive Mapping",
              "title": "01 MAP. PD Online for the Sunshine Coast",
              "url": "https://developmenti.sunshinecoast.qld.gov.au/"
            },
            {
              "name": "Flood Mapping",
              "title": "01 MAP. Get the current flood maps from Development.i",
              "url": "https://scrc.maps.arcgis.com/"
            },
            {
              "name": "Development codes (All)",
              "title": "02 PLAN. 2014",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407391/File/document"
            },
            {
              "name": "Dual Occupancy Code",
              "title": "02 PLAN. 2014",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407390/File/document"
            },
            {
              "name": "Dwelling House Code",
              "title": "02 PLAN. 2014",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407391/File/document"
            },
            {
              "name": "Standard details and drawings",
              "title": "04 STANDARDS",
              "url": "https://www.sunshinecoast.qld.gov.au/"
            },
            {
              "name": "Crossover Checklist",
              "title": "05 DRIVEWAY. Provides offsets for assets",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/RecordHtml/20057629"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.sunshinecoast.qld.gov.au/building-work/construction-of-vehicle-crossovers"
            },
            {
              "name": "Driveway Fact Sheet 2",
              "title": "05 DRIVEWAY",
              "url": "https://www.sunshinecoast.qld.gov.au/building-work/construction-of-vehicle-crossovers"
            },
            {
              "name": "RS-049",
              "title": "05 DRIVEWAY",
              "url": "https://www.sunshinecoast.qld.gov.au/building-work/construction-of-vehicle-crossovers"
            },
            {
              "name": "RS-056",
              "title": "05 DRIVEWAY. Rural crossovers",
              "url": "https://www.sunshinecoast.qld.gov.au/building-work/construction-of-vehicle-crossovers"
            },
            {
              "name": "RS-056 rural",
              "title": "05 DRIVEWAY. Rural crossovers",
              "url": "https://www.sunshinecoast.qld.gov.au/building-work/construction-of-vehicle-crossovers"
            },
            {
              "name": "Stormwater Fact Sheet",
              "title": "06 STORMWATER. Points of discharge and rubble pits",
              "url": "https://www.sunshinecoast.qld.gov.au/"
            },
            {
              "name": "Dual occupancy fact sheet",
              "title": "07 TIPS",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407390/File/document"
            },
            {
              "name": "Planning scheme area",
              "title": "07 TIPS",
              "url": "https://www.sunshinecoast.qld.gov.au/"
            },
            {
              "name": "Secondary dwelling fact sheet",
              "title": "07 TIPS",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407391/File/document"
            },
            {
              "name": "Shed Fact Sheet",
              "title": "07 TIPS",
              "url": "https://www.sunshinecoast.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Ipswich (ICC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.ipswich.qld.gov.au/"
            },
            {
              "name": "Development.i Interactive Mapping",
              "title": "01 MAP",
              "url": "https://developmenti.ipswich.qld.gov.au/"
            },
            {
              "name": "Historic Flood Maps",
              "title": "01 MAP. Get the current flood maps from Development.i",
              "url": "https://developmenti.ipswich.qld.gov.au/"
            },
            {
              "name": "Dwelling Code General Building Guide",
              "title": "02 PLAN. General building and setback guide for a residential dwelling",
              "url": "https://www.ipswich.qld.gov.au/"
            },
            {
              "name": "Dwelling Code Ref 12.6.1 and 12.6.2",
              "title": "02 PLAN. Refer to 12.6, pages 82 to 90, for setbacks. Hint MP 1.1 and MP 1.2",
              "url": "https://www.ipswichplanning.com.au/"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/Services/Planning-and-Building/Development-Assessment/Operational-Works-and-Construction/Driveway-Approvals"
            },
            {
              "name": "SR.12 Crossover without kerb",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/Services/Planning-and-Building/Standard-Drawings-and-Other-Technical-Specifications"
            },
            {
              "name": "SR.12 Driveway Profile",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/Services/Planning-and-Building/Development-Assessment/Operational-Works-and-Construction/Driveway-Approvals"
            },
            {
              "name": "SR.16 Rural Driveway with culvert",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/Services/Planning-and-Building/Development-Assessment/Operational-Works-and-Construction/Driveway-Approvals"
            },
            {
              "name": "Soakage Pits",
              "title": "06 STORMWATER",
              "url": "https://www.ipswich.qld.gov.au/"
            },
            {
              "name": "Retaining Walls",
              "title": "07 TIPS",
              "url": "https://www.ipswich.qld.gov.au/Services/Planning-and-Building/Standard-Drawings-and-Other-Technical-Specifications"
            }
          ]
        },
        {
          "name": "Somerset (SRC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "eServices Mapping",
              "title": "01 MAP",
              "url": "https://eservices.somerset.qld.gov.au/"
            },
            {
              "name": "Property Enquiry",
              "title": "01 MAP",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "SRC Planning Scheme",
              "title": "01 SCHEME",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "SRC-ROAD-012",
              "title": "05 DRIVEWAY. Residential driveway invert and slab or tracks",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "SRC-ROAD-015 No Kerb",
              "title": "05 DRIVEWAY. Residential driveway invert crossing, no kerb",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "SRC-ROAD-016 Rural with Culvert",
              "title": "05 DRIVEWAY",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "Standard Roofwater Outlets",
              "title": "06 STORMWATER",
              "url": "https://www.somerset.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Logan (LCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.logan.qld.gov.au/"
            },
            {
              "name": "Flood Mapping",
              "title": "01 MAP",
              "url": "https://flood.logan.qld.gov.au/"
            },
            {
              "name": "Interactive Mapping",
              "title": "01 MAP",
              "url": "https://loganhub.com.au/"
            },
            {
              "name": "Property Report",
              "title": "01 MAP",
              "url": "https://loganhub.com.au/"
            },
            {
              "name": "Planning Scheme",
              "title": "02 PLAN. eScheme, dwelling house code",
              "url": "https://logan.isoplan.com.au/"
            },
            {
              "name": "Standard drawings LCC",
              "title": "04 STANDARDS. 1 Feb 2016",
              "url": "https://logan.isoplan.com.au/"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.logan.qld.gov.au/files/assets/public/v/2/planning-and-building/documents/driveway_fact_sheet.pdf"
            },
            {
              "name": "Kerb Profiles",
              "title": "05 DRIVEWAY. Rural vehicle crossing",
              "url": "https://www.logan.qld.gov.au/planning-and-building/building/driveways"
            },
            {
              "name": "RS-049",
              "title": "05 DRIVEWAY. 01/2019. Low density vehicle crossing 1 of 2",
              "url": "https://www.logan.qld.gov.au/planning-and-building/building/driveways"
            },
            {
              "name": "RS-050",
              "title": "05 DRIVEWAY. 10/2017. Low density vehicle crossing 2 of 2",
              "url": "https://www.logan.qld.gov.au/planning-and-building/building/driveways"
            },
            {
              "name": "RS-056",
              "title": "05 DRIVEWAY. 06/2014. Rural vehicle crossing",
              "url": "https://www.logan.qld.gov.au/planning-and-building/building/driveways"
            },
            {
              "name": "Kerb Outlets",
              "title": "06 STORMWATER. 06/2014",
              "url": "https://www.logan.qld.gov.au/planning-and-building/building/driveways"
            },
            {
              "name": "Rubble Pits on rural only",
              "title": "06 STORMWATER. 06/2014. Rubble pits are only allowed on rural lots",
              "url": "https://www.logan.qld.gov.au/"
            },
            {
              "name": "Dwellings Fact Sheet",
              "title": "07 TIP. 06/2014",
              "url": "https://www.logan.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Redland (RCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Development.i Interactive Mapping",
              "title": "01 MAP",
              "url": "https://developmenti.redland.qld.gov.au/"
            },
            {
              "name": "eMap",
              "title": "01 MAP",
              "url": "https://redlandcity.maps.arcgis.com/"
            },
            {
              "name": "Flood Mapping",
              "title": "01 MAP",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Planning Scheme (Full)",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Planning Scheme Document",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Storm Tide Map 1 of 2",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Storm Tide Map 2 of 2",
              "title": "02 PLAN",
)JSON"
R"JSON(
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "BOI BOS BOA",
              "title": "04 STANDARDS",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "R-RCC-1 Driveway Crossover",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "R-RCC-1 Driveway Wing Drawings",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "R-RCC-17 Driveway with swale",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "RS-056 Driveway Rural",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Stormwater Fact Sheet",
              "title": "06 STORMWATER. A rubble pit is allowed. Hydraulics may be required",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Multi Dwelling Design Guide",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Multi Dwelling Fact Sheet",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Res Zoning Overview",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/"
            },
            {
              "name": "Storm Tide Information Page",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Gold Coast (GCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "City Plan Map",
              "title": "01 MAP",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building"
            },
            {
              "name": "Full City Plan",
              "title": "02 PLAN",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building"
            },
            {
              "name": "PD Online",
              "title": "02 PLAN. For approvals already in progress. Use the map instead",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building"
            },
            {
              "name": "Residential Zone Code",
              "title": "02 PLAN. Low 6.2.1, medium 6.2.2, high 6.2.3",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building"
            },
            {
              "name": "Driveway Checklist",
              "title": "06 DRIVEWAY. Select no for everything to view all requirements",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "RSD-010 Longitudinal Driveway",
              "title": "06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "RSD-100 Vehicle Crossing",
              "title": "06 DRIVEWAY. Dual occupancy, dwelling and multi dwelling standard",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "Tree Removal notes",
              "title": "06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "Bushfire Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "Flood Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "Residential Fencing",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/"
            },
            {
              "name": "Sloping Sites Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/"
            }
          ]
        },
        {
          "name": "Noosa (NSC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Interactive Mapping",
              "title": "01 MAP",
              "url": "https://noo.spatial.t1cloud.com/"
            },
            {
              "name": "Dwelling Fact Sheet",
              "title": "02 PLAN",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Planning Scheme (Full)",
              "title": "02 PLAN",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Low Density House Code",
              "title": "03 PLAN",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Standard Drawings",
              "title": "04 STANDARD",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "RS-049 Driveway 1 of 2",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "RS-050 Driveway 2 of 2",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "RS-056 Rural Driveway",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "RS-056.1 Rural Driveway Alt",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "RS-80 Kerb Profiles",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Stormwater Guidelines",
              "title": "06 STORMWATER",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Coastal Hazards",
              "title": "07 TIP",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Pools and Spas",
              "title": "07 TIP",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "QCoast2100 Guide",
              "title": "07 TIP",
              "url": "https://www.qcoast2100.com.au/"
            }
          ]
        },
        {
          "name": "Gympie (GRC)",
          "items": [
            {
              "name": "Planning Scheme 4.0",
              "title": "6.1 page 70, Residential Living Zone Code",
              "url": "https://www.gympie.qld.gov.au/"
            },
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.gympie.qld.gov.au/"
            },
            {
              "name": "Interactive Mapping",
              "title": "01 MAP",
              "url": "https://maps.gympie.qld.gov.au/"
            },
            {
              "name": "Standard Drawings",
              "title": "04 STANDARD",
              "url": "https://www.gympie.qld.gov.au/"
            },
            {
              "name": "Standard Drawings driveway",
              "title": "05 DRIVEWAY",
              "url": "https://www.gympie.qld.gov.au/"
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
