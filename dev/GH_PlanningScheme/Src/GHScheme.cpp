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
          "name": "QLD Mapping",
          "items": [
            {
              "name": "Build over infrastructure",
              "title": "Refers to MP1.4. 01 MAP",
              "url": "https://www.business.qld.gov.au/industries/building-property-development/building-construction/laws-codes-standards/queensland-development-code/build-over-infrastructure"
            },
            {
              "name": "Dial Before You Dig",
              "title": "01 MAP",
              "url": "https://smarterwx.1100.com.au/enquiries/new"
            },
            {
              "name": "Google Maps",
              "title": "01 MAP",
              "url": "https://www.google.com.au/maps"
            },
            {
              "name": "QLD Globe",
              "title": "01 MAP",
              "url": "https://qldglobe.information.qld.gov.au/"
            }
          ]
        },
        {
          "name": "NOTES",
          "items": [
            {
              "name": "QLD Pool Safety",
              "title": "01 NOTES",
              "url": "https://www.qld.gov.au/housing/buying-owning-home/pool-safety"
            }
          ]
        }
      ]
    },
    {
      "name": "Councils",
      "groups": [
        {
          "name": "Brisbane City Council (BCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.brisbane.qld.gov.au/"
            },
            {
              "name": "Brisbane City ePlan",
              "title": "(Unlikely to work for very new estates). 01 MAP",
              "url": "https://cityplan.brisbane.qld.gov.au/eplan"
            },
            {
              "name": "BCC Dual Occupancy",
              "title": "02 PLAN",
              "url": "https://cityplan.brisbane.qld.gov.au/eplan/rules/0/161/0/0/0/240"
            },
            {
              "name": "BCC Dwelling House Code",
              "title": "Lots over 450sqm. 02 PLAN",
              "url": "https://cityplan.brisbane.qld.gov.au/eplan/rules/0/162/0/0/0/240"
            },
            {
              "name": "BCC Small Lot Code",
              "title": "Lots under 450sqm. 02 PLAN",
              "url": "https://cityplan.brisbane.qld.gov.au/eplan/rules/0/163/0/0/0/240"
            },
            {
              "name": "BCC Driveway Fact Sheet Website",
              "title": "Point 5 regarding max driveway width for small lots. 05 DRIVEWAY",
              "url": "https://www.brisbane.qld.gov.au/laws-and-permits/laws-and-permits-for-residents/footpaths-and-driveways/driveway-permits/residential-driveway-permits"
            },
            {
              "name": "BSD-2021 - Kerb Profiles",
              "title": "05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/20190726_-_bsd-2001_c_kerb-profiles.pdf"
            },
            {
              "name": "BSD-2022 - BCC Vehicle Crossing",
              "title": "See fact sheet also for small lot driveway. 05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/20200120_-_bsd-2022_e_vehicle-crossing_driveway_single-dwelling.pdf"
            },
            {
              "name": "BSD-2022 - BCC Vehicle Crossing",
              "title": "See fact sheet also for small lot driveway. 05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/20200120_-_bsd-2022_e_vehicle-crossing_driveway_single-dwelling.pdf"
            },
            {
              "name": "BSD-2023 - BCC Grid Crossing",
              "title": "Kerb Riser / Kerb Ramp / Grid Crossing Detail. 05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/Minor%20Amendment%20S/bsd-2023_f_vehicle-crossing-driveway_grid-crossing-and-invert-modification.pdf"
            },
            {
              "name": "BSD-2024 - Grades (3.75m Crossover)",
              "title": "See fact sheet also for small lot driveway. 05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/20171201_bsd-2024_c_vehicle-crossing-driveway_grades_3.75m-verge.pdf"
            },
            {
              "name": "BSD-2025 - Grades (4.25m Crossover)",
              "title": "See fact sheet also for small lot driveway. 05 DRIVEWAY",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/20171201_bsd-2025_c_vehicle-crossing-driveway_grades_4.25m-verge.pdf"
            },
            {
              "name": "Kerb Adaptor Detail",
              "title": "06. STORMWATER",
              "url": "https://docs.brisbane.qld.gov.au/standard-drawings/Minor-Amendment-N/8000/230602_bsd-8114_c_roofwater-drainage-connection_kerb-adaptor-installation.pdf"
            },
            {
              "name": "Surface Drainage",
              "title": "Rubble Pit is not a lawful point of discharge!. 06. STORMWATER",
              "url": "https://docs.brisbane.qld.gov.au/City%20Plan/Standard%20Drawings/8000%20-%20Stormwater%20drainage%20and%20Water%20Quality/bsd-8113_c_roof-and-surface-water-drainage-for-site-developments.pdf"
            },
            {
              "name": "Traditiona Character Guide",
              "title": "07. TIPS",
              "url": "https://www.brisbane.qld.gov.au/sites/default/files/documents/2020-02/20200203-traditional-housing-design-guide.pdf"
            }
          ]
        },
        {
          "name": "Moreton Bay Regional Council (MBRC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.moretonbay.qld.gov.au/"
            },
            {
              "name": "Flood check",
              "title": "E-Mapping for flood check property report. 01 MAP (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/Services/Property-Ownership/Flooding/Flood-Check"
            },
            {
              "name": "My Property Lookup",
              "title": "(Unlikely to work for very new estates). 01 MAP",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Planning-Schemes/My-Property-Look-Up"
            },
            {
              "name": "E-SCHEME - Version 7",
              "title": "Contains all planning SCHEMES in this table eg. Sections 03 and 04. 02 PLAN (01/2016)",
              "url": "https://consult.moretonbay.qld.gov.au/kpse/event/45F72852-752D-445F-B1F2-05075914CC34/section/s1360106863373"
            },
            {
              "name": "9.4.3 Site earthworks code",
              "title": "03 SCHEME (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/2/services/building-development/mbrc-plan/v7/mbrc-planning-scheme-part-9.4.3.pdf"
            },
            {
              "name": "Flood, Overland, Coastal",
              "title": "Planning scheme for Flood, Overlans Flow and Coastal Areas. 03 SCHEME (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/mbrc-plan/psp/v6/flood_hazard_coastal_hazard_overland.pdf"
            },
            {
              "name": "Landslide",
              "title": "Landslide Hazard Areas. 03 SCHEME (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/mbrc-plan/psp/v6/landslide_hazard.pdf"
            },
            {
              "name": "9.3 Dwelling House Codes",
              "title": "04 SETBACKS (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/2/services/building-development/mbrc-plan/v7/mbrc-planning-scheme-part-9.3.1.pdf"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "Refer to 14.1 Driveway crossover and driveway. 05 DRIVEWAY",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/mbrc-plan/psp/v6/integrated_design_appendix_a.pdf"
            },
            {
              "name": "Driveway Info-Site",
              "title": "05 DRIVEWAY",
              "url": "https://www.moretonbay.qld.gov.au/Services/Building-Development/Building/Residential-Driveway"
            },
            {
              "name": "RS-049",
              "title": "Low Density Vehicle Crossing 1/2. 05 DRIVEWAY (01/2019)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/2/services/building-development/standard-drawings/standard-drawing-rs-049.pdf"
            },
            {
              "name": "RS-050",
              "title": "Low Density Vehicle Crossing 2/2. 05 DRIVEWAY (10/2017)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/2/services/building-development/standard-drawings/standard-drawing-rs-050.pdf"
            },
            {
              "name": "RS-056",
              "title": "Rural Vehicle Crossing. 05 DRIVEWAY (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/standard-drawings/standard-drawing-rs-056.pdf"
            },
            {
              "name": "SW Fact sheet",
              "title": "SW & Rubble Pits for Domestic Buildings. 06 STORMWATER (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/building-plumbing/stormwater-for-domestic-properties-fact-sheet.pdf"
            },
            {
              "name": "Pool Backwash Fact Sheet",
              "title": "Detail of pool backwash discharge pit in non-sewered areas. 07 POOL (06/2014)",
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/building-plumbing/pool-backwash-in-unsewered-areas-fact-sheet.pdf"
            },
            {
              "name": "Pool Backwash Fact Sheet 2",
              "title": "Detail of pool backwash connection in sewered areas. 07 POOL (06/2014)",
)JSON"
R"JSON(
              "url": "https://www.moretonbay.qld.gov.au/files/assets/public/v/1/services/building-development/building-plumbing/pool-backwash-in-sewered-areas-fact-sheet.pdf"
            }
          ]
        },
        {
          "name": "Sunshine Coast Council (SCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.sunshinecoast.qld.gov.au/development"
            },
            {
              "name": "Development.i Interactive Mapping",
              "title": "PD Online for Sunshine Coast. 01 MAP",
              "url": "https://developmenti.sunshinecoast.qld.gov.au/Home/"
            },
            {
              "name": "Flood Mapping",
              "title": "Note: you should get new flood maps from Development.i Site Report. 01 MAP",
              "url": "https://scrc.maps.arcgis.com/apps/webappviewer/index.html?id=c4259d59fa3e41d38eb5b739020bc2b0&utm_source=sunshine%2Bcoast%2Bcouncil&utm_medium=website"
            },
            {
              "name": "Development codes (All)",
              "title": "02 PLAN (2014)",
              "url": "https://www.sunshinecoast.qld.gov.au/development/planning-documents/sunshine-coast-planning-scheme-2014/view-the-sunshine-coast-planning-scheme-2014-text/part-9-development-codes"
            },
            {
              "name": "Dual Occupancy Code",
              "title": "02 PLAN (2014)",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407390/File/document"
            },
            {
              "name": "Dwelling House Code",
              "title": "02 PLAN (2014)",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/22407391/File/document"
            },
            {
              "name": "Standard details & drawings",
              "title": "04 STANDARDS",
              "url": "https://www.sunshinecoast.qld.gov.au/development/development-tools-and-guidelines/infrastructure-guidelines-and-standards/standard-engineering-drawings/standard-drawings-index-roads-streets"
            },
            {
              "name": "Crossover Checklist",
              "title": "Provides offsets for assets. 05 DRIVEWAY",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/RecordHtml/20057629"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/RecordHtml/20057632"
            },
            {
              "name": "Driveway Fact Sheet 2",
              "title": "05 DRIVEWAY",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/RecordHtml/20057630"
            },
            {
              "name": "RS-049",
              "title": "05 DRIVEWAY",
              "url": "https://assets-au-scc.kc-usercontent.com/330b87ea-148b-3ecf-9857-698f2086fe8d/94d72e1f-412f-41ba-acb6-99b79cefe2ae/26D80B2C-F429-4055-B61B-6110FFA16B22?utm_source=sunshine%2Bcoast%2Bcouncil&utm_medium=website"
            },
            {
              "name": "RS-056",
              "title": "Rural Crossovers. 05 DRIVEWAY",
              "url": "https://assets-au-scc.kc-usercontent.com/330b87ea-148b-3ecf-9857-698f2086fe8d/d13d565e-7ffa-4437-b0d4-79ee7aa41661/84C6CFDF-5D95-4A72-8F2E-FF25E26124A2?utm_source=sunshine%2Bcoast%2Bcouncil&utm_medium=website"
            },
            {
              "name": "RS-056",
              "title": "Rural Crossovers. 05 DRIVEWAY",
              "url": "https://assets-au-scc.kc-usercontent.com/330b87ea-148b-3ecf-9857-698f2086fe8d/d13d565e-7ffa-4437-b0d4-79ee7aa41661/84C6CFDF-5D95-4A72-8F2E-FF25E26124A2?utm_source=sunshine%2Bcoast%2Bcouncil&utm_medium=website"
            },
            {
              "name": "Stormwater Fact Sheet",
              "title": "Mentions points of discharge and rubble pits. 06 STORMWATER",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/RecordHtml/20056342"
            },
            {
              "name": "Dual occupancy fact sheet",
              "title": "07 TIPS",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/21571396/File/document"
            },
            {
              "name": "Plannig shceme area",
              "title": "07 TIPS",
              "url": "https://assets-au-scc.kc-usercontent.com/330b87ea-148b-3ecf-9857-698f2086fe8d/ec4dd18c-d7f2-4a2b-8bf7-ba3159f9049b/1DDC7A96-30E8-4D0E-A330-9CE4D423D950?utm_source=sunshine%2Bcoast%2Bcouncil&utm_medium=website"
            },
            {
              "name": "Secondary dwelling fact sheet",
              "title": "07 TIPS",
              "url": "https://publicdocs.scc.qld.gov.au/hpecmwebdrawer/Record/21571402/File/document"
            },
            {
              "name": "Shed Fact Sheet",
              "title": "07 TIPS",
              "url": "https://www.sunshinecoast.qld.gov.au/development/building/sheds"
            }
          ]
        },
        {
          "name": "Ipswich City Council (ICC)",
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
              "title": "Note: you should get new flood maps from Development.i Site Report. 01 MAP",
              "url": "https://developmenti.ipswich.qld.gov.au/"
            },
            {
              "name": "Dwelling Code General Building Guide",
              "title": "General building and setback guide for residential dwellings. 02 PLAN",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0003/35094/General-Building-Guidelines.pdf"
            },
            {
              "name": "Dwelling Code Ref.12.6.1 & 12.6.2",
              "title": "Refer to 12.6 From Page 82(8)-90 for Setbacks (Hint: MP1.1 & MP1.2). 02 PLAN",
              "url": "https://www.ipswichplanning.com.au/__data/assets/pdf_file/0020/1955/ips_part_12_div_06_residential_code.pdf"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0020/67151/Fact-Sheet-Driveway.pdf"
            },
            {
              "name": "SR.12 Crossover without kerb",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0014/8402/sd_r15.pdf"
            },
            {
              "name": "SR.12 Driveway Profile",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0007/8962/sd_r12.pdf"
            },
            {
              "name": "SR.16 Rural Driveway with culvert",
              "title": "05 DRIVEWAY",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0019/8209/sd_r16.pdf"
            },
            {
              "name": "Soakage Pits",
              "title": "06 STORMWATER",
              "url": "https://www.ipswich.qld.gov.au/__data/assets/pdf_file/0016/10807/soakage_pit_guideline_drawing.pdf"
            },
            {
              "name": "Retaining Walls",
              "title": "07 TIPS",
              "url": "https://edoc.ipswich.qld.gov.au/objective/download.php?id=A4162018&ext=pdf&env=iccecm&plat=pdonline"
            }
          ]
        },
        {
          "name": "Somerset Regional Council (SRC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.somerset.qld.gov.au/"
            },
            {
              "name": "eServices Mapping",
              "title": "01 MAP",
              "url": "https://eservices.somerset.qld.gov.au/mapping.aspx"
            },
            {
              "name": "Property Enquiry",
              "title": "01 MAP",
              "url": "https://www.somerset.qld.gov.au/our-services/property-enquiry"
            },
            {
              "name": "SRC Planning Scheme",
              "title": "01 SCHEME",
              "url": "https://www.somerset.qld.gov.au/downloads/file/2526/somerset-region-planning-scheme-version-4-2"
            },
            {
              "name": "SRC-ROAD-012",
              "title": "RESIDENTIAL DRIVEWAY INVERT AND SLAB OR TRACKS. 05 DRIVEWAY",
              "url": "https://www.somerset.qld.gov.au/downloads/file/736/src-road-012-residential-driveway-invert-and-slab-or-tracks"
            },
            {
              "name": "SRC-ROAD-015 No Kerb",
              "title": "RESIDENTIAL DRIVEWAY INVERT CROSSING NO KERB. 05 DRIVEWAY",
              "url": "https://www.somerset.qld.gov.au/downloads/file/739/src-road-015b-driveway-invert-crossing-for-areas-without-kerb-and-channel"
            },
            {
              "name": "SRC-ROAD-016 Rural with Culvert",
              "title": "05 DRIVEWAY",
              "url": "https://www.somerset.qld.gov.au/downloads/file/740/src-road-016b-rural-road-driveway-with-pipe-crossing"
            },
            {
              "name": "Standard Roofwater Outlets",
              "title": "06 STORMWATER",
              "url": "https://www.somerset.qld.gov.au/downloads/file/741/src-road-017-kerb-and-channel-roofwater-kerb-adapter-detail"
            }
          ]
        },
        {
          "name": "Logan City Council (LCC)",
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
              "url": "https://loganhub.com.au/interactive-mapping"
            },
            {
              "name": "Property Report",
              "title": "01 MAP",
              "url": "https://loganhub.com.au/interactive-mapping"
            },
            {
              "name": "Planning Scheme",
              "title": "eScheme - Dwelling House Code. 02 PLAN (1 Feb 2016)",
              "url": "https://logan.isoplan.com.au/eplan/rules/0/137/0/0/0/192"
            },
            {
              "name": "Stanard drawings LCC",
              "title": "04 STANDARDS (1 Feb 2016)",
              "url": "https://logan.isoplan.com.au/eplan/rules/0/121/0/0/0/192"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.logan.qld.gov.au/downloads/file/1518/vehicular-driveway-crossover-fact-sheet-"
            },
            {
              "name": "Kerb Profiles",
              "title": "Rural Vehicle Crossing. 05 DRIVEWAY (06/2014)",
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Kerb+and+Channel/IPWEA+RS-080+Kerb+and+channel+-+Profiles+and+dimensions.pdf"
            },
            {
              "name": "RS-049",
              "title": "Low Density Vehicle Crossing 1/2. 05 DRIVEWAY (01/2019)",
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Crossovers/IPWEA+RS-049+Vehicle+crossings+-+Residential+driveways+-+Plan+1+of+2.pdf"
            },
            {
              "name": "RS-050",
              "title": "Low Density Vehicle Crossing 2/2. 05 DRIVEWAY (10/2017)",
)JSON"
R"JSON(
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Crossovers/IPWEA+RS-050+Vehicle+crossings+-+Residential+driveways+-+Plan+2+of+2.pdf"
            },
            {
              "name": "RS-056",
              "title": "Rural Vehicle Crossing. 05 DRIVEWAY (06/2014)",
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Crossovers/IPWEA+RS-056+Vehicle+crossings+-+Rural+driveway.pdf"
            },
            {
              "name": "Kerb Outlets",
              "title": "06 STORMWATER (06/2014)",
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Kerb+and+Channel/IPWEA+RS-081+Kerb+and+channel+-+Residential+drainage+connections.pdf"
            },
            {
              "name": "Rubble Pits on rural only",
              "title": "Dwelling fact sheet notes Rubble Pits are only allowed on rural lots. 06 STORMWATER (06/2014)",
              "url": "https://lcc-docs-planning.s3-ap-southeast-2.amazonaws.com/root/Logan+Planning+Scheme+2015/Standard+Drawings/Movement+Infrastructure/Kerb+and+Channel/IPWEA+RS-081+Kerb+and+channel+-+Residential+drainage+connections.pdf"
            },
            {
              "name": "Dwellings Fact Sheet",
              "title": "07 TIP (06/2014)",
              "url": "https://www.logan.qld.gov.au/downloads/file/278/fact-sheet-domestic-housing"
            }
          ]
        },
        {
          "name": "Redland City Council (RCC)",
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
              "url": "https://redlandcity.maps.arcgis.com/apps/webappviewer/index.html?id=b3e7c450b99c4aa281ce24a9c747728f"
            },
            {
              "name": "Flood Mapping",
              "title": "01 MAP",
              "url": "https://www.redland.qld.gov.au/info/20016/planning_building_and_development/1225/creek_flood_mapping"
            },
            {
              "name": "Planning Scheme (Full)",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/info/20292/redland_city_plan/914/redland_city_plan_documents"
            },
            {
              "name": "Planning Scheme Document",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/6124/redland_city_plan_-_version_12.pdf"
            },
            {
              "name": "Storm Tide Map 1 of 2",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/2983/overlay_map_flood_prone_ml_om-011.pdf"
            },
            {
              "name": "Storm Tide Map 2 of 2",
              "title": "02 PLAN",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/2979/overlay_map_flood_prone_isl_om-012.pdf"
            },
            {
              "name": "BOI/BOS/BOA",
              "title": "04 STANDARDS",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3005/fact_sheet_-_build_over_or_near_relevant_infrastructure.pdf"
            },
            {
              "name": "R-RCC-1 Driveway Crossover",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3085/reference_drawing_r-rcc-1_-_domestic_driveway_crossover_for_kerb_and_channel.pdf"
            },
            {
              "name": "R-RCC-1 Driveway Wing Drawings",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3083/reference_drawing_-_domestic_driveway_wing_drawing.pdf"
            },
            {
              "name": "R-RCC-17 Driveway with swale",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3086/reference_drawing_r-rsc-17_-_domestic_driveway_crossover_for_drainage_swale_type_a_streets_only.pdf"
            },
            {
              "name": "RS-056 Driveway Rural",
              "title": "05 DRIVEWAY",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3261/ipwea_standard_drawing_rs-056_-_rural_driveways_pipe_crossings.pdf"
            },
            {
              "name": "Stormwater Fact Sheet",
              "title": "Rubble pit yes, no spec provided. May req. Hydraulics. 06 STORMWATER",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/2878/stormwater_and_roofwater_drainage_fact_sheet.pdf"
            },
            {
              "name": "Multi Dwelling Design Guide",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3030/multiple_dwelling_design_guide.pdf"
            },
            {
              "name": "Multi Dwelling Fact Sheet",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3012/fact_sheet_-_multiple_dwelling_design_guide.pdf"
            },
            {
              "name": "Res Zoning Overview",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/download/downloads/id/3001/fact_sheet_-_residential_zones.pdf"
            },
            {
              "name": "Storm Tide Information Page",
              "title": "07 TIP",
              "url": "https://www.redland.qld.gov.au/info/20292/redland_city_plan/915/storm_tide_mapping_information"
            }
          ]
        },
        {
          "name": "Gold Coast City Council (GCC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.goldcoast.qld.gov.au/Home"
            },
            {
              "name": "City Plan Map",
              "title": "01 MAP",
              "url": "https://cityplan.goldcoast.qld.gov.au/eplan/property/0/0/210"
            },
            {
              "name": "Full City Plan",
              "title": "02 PLAN",
              "url": "https://cityplan.goldcoast.qld.gov.au/eplan/rules/0/224/0/0/0/210"
            },
            {
              "name": "PD Online",
              "title": "For approvals already in progress. Use map instead. 02 PLAN",
              "url": "https://cogc.cloud.infor.com/ePathway/ePthProd/web/GeneralEnquiry/EnquiryLists.aspx?ModuleCode=LAP"
            },
            {
              "name": "Residential Zone Code",
              "title": "Low 6.2.1, Med 6.2.2, High 6.2.3 Res.. 02 PLAN",
              "url": "https://cityplan.goldcoast.qld.gov.au/eplan/rules/0/37/0/0/0/210"
            },
            {
              "name": "Driveway Checklist",
              "title": "Select No for everything to view all requirements. 06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building/Development-applications/DA-types/Driveways-vehicular-crossings/Standard-vehicular-crossing/Vehicular-crossing-checklist"
            },
            {
              "name": "RSD-010 Longitudinal Driveway",
              "title": "06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/3/pdfs/brochures-amp-factsheets/standard-drawings-rsd-101-residential-driveways-sheet-2.pdf"
            },
            {
              "name": "RSD-100 Vehicle Crossing",
              "title": "Dual occ, Dwelling and Multi dwelling required standard is NMP1.1. 06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/3/pdfs/brochures-amp-factsheets/standard-drawings-rsd-100-residential-driveways-sheet-1.pdf"
            },
            {
              "name": "Tree Removal notes",
              "title": "06 DRIVEWAY",
              "url": "https://www.goldcoast.qld.gov.au/Planning-building/Development-applications/DA-types/Driveways-vehicular-crossings/Combined-non-standard-vehicular-crossing-tree-removal"
            },
            {
              "name": "Bushfire Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/2/pdfs/brochures-amp-factsheets/bushfire-resilient-design-guideline.pdf"
            },
            {
              "name": "Flood Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/3/pdfs/brochures-amp-factsheets/flood-resilient-guide.pdf"
            },
            {
              "name": "Residential Fencing",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/3/pdfs/brochures-amp-factsheets/guide-for-residential-fences.pdf"
            },
            {
              "name": "Sloping Sites Guide",
              "title": "07 TIP",
              "url": "https://www.goldcoast.qld.gov.au/files/sharedassets/public/v/2/pdfs/brochures-amp-factsheets/building-on-sloping-sites.pdf"
            }
          ]
        },
        {
          "name": "Noosa Shire Council (NSC)",
          "items": [
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.noosa.qld.gov.au/"
            },
            {
              "name": "Interactive Mapping",
              "title": "01 MAP",
              "url": "https://noo.spatial.t1cloud.com/spatial/intramaps/?project=Public&module=Noosa%20Plan%202020&configId=64251f07-9411-4a61-930e-2bd9b45d8fff&startToken=bb111758-3a9c-4e51-9f54-a20dc272b2ab"
            },
            {
              "name": "Dwelling Fact Sheet",
              "title": "02 PLAN",
              "url": "https://www.noosa.qld.gov.au/downloads/file/4138/fact-sheet-2-dwelling-house"
            },
            {
              "name": "Planning Scheme (Full)",
              "title": "02 PLAN",
              "url": "https://noo-prod-icon.saas.t1cloud.com/Pages/Plan/Book.aspx?exhibit=Current"
            },
            {
              "name": "Low Dens. House Code",
              "title": "03 PLAN",
              "url": "https://noo-prod-icon.saas.t1cloud.com/Pages/Plan/Book.aspx?exhibit=Current"
            },
            {
              "name": "Standard Drawings",
              "title": "04 STANDARD",
              "url": "https://www.noosa.qld.gov.au/planning-development/development-tools-guidelines/standard-drawings"
            },
            {
              "name": "Driveway Fact Sheet",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/3537/vehicle-crossover-fact-sheet-pack"
            },
            {
              "name": "RS-049 Driveway 1 of 2",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1722/sd-roads-rs-049"
            },
            {
              "name": "RS-050 Driveway 2 of 2",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1731/sd-roads-rs-050"
            },
            {
              "name": "RS-056 Rural Driveway",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1726/sd-roads-rs-056"
            },
            {
              "name": "RS-056.1 Rural Driveway Alt.",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/2151/sd-roads-rs056-and-rs056-1-concrete-alternative"
            },
)JSON"
R"JSON(
            {
              "name": "RS-80 Kerb Profiles",
              "title": "05 DRIVEWAY",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1734/ipwea-rs-080"
            },
            {
              "name": "Stormwater Guidelines",
              "title": "06 STORMWATER",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1478/stormwater-guidelines"
            },
            {
              "name": "Coastal Hazards",
              "title": "07 TIP",
              "url": "https://www.noosa.qld.gov.au/planning-development/the-noosa-plan/coastal-hazards-mapping"
            },
            {
              "name": "Pools & Spas",
              "title": "07 TIP",
              "url": "https://www.noosa.qld.gov.au/downloads/file/1487/swimming-pools-and-spas-information-sheet"
            },
            {
              "name": "QCoast2100 Guide",
              "title": "07 TIP",
              "url": "https://www.qcoast2100.com.au/downloads/file/55/minimum-standards-and-guideline"
            }
          ]
        },
        {
          "name": "Gympie Regional Council (GRC)",
          "items": [
            {
              "name": "Planning Scheme 4.0",
              "title": "6.1 P70 Residential Living Zone Code. 00 PLAN",
              "url": "https://www.gympie.qld.gov.au/downloads/file/5065/planning-scheme-v4-0"
            },
            {
              "name": "Council Website",
              "title": "00 WEBSITE",
              "url": "https://www.gympie.qld.gov.au/"
            },
            {
              "name": "Interactive Mapping",
              "title": "01 MAP",
              "url": "https://maps.gympie.qld.gov.au/IntraMaps23A/?project=PublicWeb&module=Property"
            },
            {
              "name": "Standard Drawings",
              "title": "04 STANDARD",
              "url": "https://www.gympie.qld.gov.au/downloads/file/4044/standard-drawing-index"
            },
            {
              "name": "Standard Drawings",
              "title": "05 DRIVEWAY",
              "url": "https://www.gympie.qld.gov.au/downloads/file/4044/standard-drawing-index"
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

std::string SaveScheme (const std::vector<SchemeCategory>& categories)
{
	GhValue root;
	root.kind = GhValue::Object;
	GhValue list;
	list.kind = GhValue::Array;
	for (const SchemeCategory& category : categories) {
		GhValue row;
		row.kind = GhValue::Object;
		GhValue name; name.kind = GhValue::String; name.s = category.name;
		row.o.emplace_back ("name", name);
		GhValue groups;
		groups.kind = GhValue::Array;
		for (const SchemeGroup& group : category.groups) {
			GhValue g;
			g.kind = GhValue::Object;
			GhValue gname; gname.kind = GhValue::String; gname.s = group.name;
			g.o.emplace_back ("name", gname);
			GhValue items;
			items.kind = GhValue::Array;
			for (const SchemeLink& link : group.items) {
				GhValue item;
				item.kind = GhValue::Object;
				GhValue iname; iname.kind = GhValue::String; iname.s = link.name;
				GhValue title; title.kind = GhValue::String; title.s = link.title;
				GhValue url; url.kind = GhValue::String; url.s = link.url;
				item.o.emplace_back ("name", iname);
				item.o.emplace_back ("title", title);
				item.o.emplace_back ("url", url);
				items.a.push_back (item);
			}
			g.o.emplace_back ("items", items);
			groups.a.push_back (g);
		}
		row.o.emplace_back ("groups", groups);
		list.a.push_back (row);
	}
	root.o.emplace_back ("categories", list);
	return GhWrite (root);
}
