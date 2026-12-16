# GRAPHIHARD TOOLS BETA

An offline ArchiCAD plugin installer and toolkit for Windows. No login, no subscription, no cloud — everything runs locally.

This repository is the GRAPHIHARD installer project. It holds the installer build files, the tool source, packaged add-ons and packaged GDL objects, together. Version 0.4.22 is the current installer. It carries the trigonometry and bench palettes, the planning scheme, the NCC code book, mapping, quick links and the job checklist, along with the earlier palettes and the objects. It installs into **ArchiCAD 27, 28, 29 and 30**.

## IMPORTANT All Users
1. Close all ArchiCAD instances before running the installer
2. Run the installer as administrator
3. The browser and Windows Defender will flag that .EXE installer and make it difficult to install with warnings, because it is not a common installer and it is not signed by a certificate authority. When downloading select Keep > Keep anyway, when installing, More Info > Install anyway. (You should never do this if you don't know the source of the installer, the full source code is available here to run a check or build yourself and you can find me in the Graphisoft forums [Pato99] although I don't visit often I will get PM's to my email)
4. I'm open to feedback, ideas and donations (there is no donation portal yet)

## IMPORTANT GH AI Renderer users 
1. When pasting in your OpenAI API secret there is a high chance of an extra space at the end of the string causing 401 error. Make sure 100% there is no space at the start or end of the key string
2. For the image reference input, paste in the full path including the filename and extension. If you use Windows 11 'Copy file path', you must delete the quotation marks on both ends of the string (No quotations or spaces)
3. Current API usage looks about 44 cents AUD per image and takes about 30-60 seconds to produce an image 09/Dec/26

## ⚠ Disclaimer — Read Before Installing

**Use at your own risk.** The author is **not responsible** for any loss of data, work, or file corruption resulting from the use of these tools or objects. **Always back up your work and test before using in a live project.** Thise tools are in BETA testing and while useable, they are not yet full releases so there will be bugs, come back often to see if there are any updates or new plug-ins.

If ArchiCAD misbehaves (freezes, crashes, or corrupts files) after installing these tools:

1. **Uninstall everything** (use the installer's *Uninstall All*, or remove the add-on/object files manually).
2. **Verify ArchiCAD works again** — open a project, edit, save, and confirm normal behaviour.
3. **Reinstall one tool at a time**, testing ArchiCAD after each, to isolate the culprit.

These add-ons are built and tested for **Windows** only. They are **not supported on macOS**.

## What's Included

The project holds two kinds of thing. The tools are ArchiCAD add-ons, and they go in with the installer from the Releases page, or you can build them from the source in this repository. The objects are GDL library parts, and those can be downloaded from `packages/` and added to a library on their own if that is all you want.

### Tools (ArchiCAD Add-ons / .apx)

| Tool | Description | Image |
|------|-------------|-------|
| **GH Calculator** | Floating calculator that can be pinned to your screen |<img height="300" alt="image" src="https://github.com/user-attachments/assets/2ba154d5-fb2d-46fb-ae75-d0662c37b845" />|
| **GH Formula** | Floating scientific calculator with expression input and live results |<img height="300" alt="image" src="https://github.com/user-attachments/assets/6a2afb87-20ee-416d-8f7f-c1e2d1e7bedc" />|
| **GH Trigonometry** | Slope converter for degrees/minutes/seconds, decimal degrees, angle, percentage and rise:run, plus a height and length calculator |<img height="300" alt="image" src="https://github.com/user-attachments/assets/cc14bf76-00a1-4e5e-ae5e-ce232d6ffcb5" />|
| **GH Benchy** | Site bench palette, plus a slab list from JSON: bench RL plus the slab height, then alfresco, backblade and pool levels |<img height="300" alt="image" src="https://github.com/user-attachments/assets/7c05fab8-fee9-4ed9-b50d-1d76052f9100" />|
| **GH Planning Scheme** | Collapsible list of planning links from a JSON file, with Location so the file can move |<img height="300" alt="image" src="https://github.com/user-attachments/assets/649f6169-bb55-4053-a430-055218d0a588" />|
| **GH Code Book** | Create your own list of codes. eg. NCC volumes and parts in order, each opening the ABCB page |<img height="300" alt="image" src="https://github.com/user-attachments/assets/8947cb7e-5ff3-4faf-813d-d05da4157a93" />|
| **GH Mapping** | Google Maps, Nearmap and Queensland Globe, each on its own tab |<img height="300" alt="image" src="https://github.com/user-attachments/assets/e6b277f5-c766-477e-a736-6632ed2432bf" />|
| **GH Quick Links** | Small palette with five-columns from a JSON file, Text or emoji |<img height="83" alt="image" src="https://github.com/user-attachments/assets/d10a70ac-cd4b-4c3a-b9db-81965e4c695f" />|
| **GH Checklist** | Open an example, save it beside the PLN, then tick rows. The signed-by column keeps your full username and time stamp, keep notes in AC for the team |<img width="657" height="972" alt="image" src="https://github.com/user-attachments/assets/466902e7-2288-4ff1-8030-e80d26f21b89" />|
| **GH Audio Manager** | Floating Windows audio stream manager for inside ArchiCAD |<img Height="167" alt="image" src="https://github.com/user-attachments/assets/0c006576-4462-4367-891b-4dfaed51925d" />|
| **GH YouTube** | Watch YouTube inside ArchiCAD using its built-in browser |<img height="300" alt="image" src="https://github.com/user-attachments/assets/68b62bc8-1559-4ca4-968d-5105d10831c5" />|
| **GH Mod Manager** | ArchiCAD Block manager or Mod Manager allows you to browse a folder with MOD, CAD, 3D, IMG and PDF filters. A module lands on the storey you have open, and DXF, DWG, pictures and PDF pages place from the same list |<img height="300" alt="image" src="https://github.com/user-attachments/assets/b3026a32-dd91-417f-8913-7abdaf323b10" />|
| **GH XML Editor** | A floating palette for viewing and editing Project Info fields that can stay on screen|<img height="300" alt="image" src="https://github.com/user-attachments/assets/9f9c88ad-f2ac-47c1-a45b-1db3bb298bb1" />|
| **GH AI Render** | 3D window AI rendering, using OpenAI's image API |<img height="300" alt="image" src="https://github.com/user-attachments/assets/f59dce1e-1016-49ff-80f6-b9a9fc8c8278" />|


GH AI Render was originally intended to be mixed-use, so it could talk to OpenAI, Stability AI, or any custom endpoint. I settled on OpenAI's API only for now, because I was happy with the cost and the results for my team.

### Objects (GDL / .gsm)

| Object | File | Description |
|--------|------|-------------|
| **Boundary Pro** | `packages/Boundary_Pro_v1.9.gsm` | A better boundary tool with configurable setback options from property lines |
| **Mirror Pro** | `packages/Mirror_Pro_v2.2.gsm` | A customisable mirror object with optional attached shaving cabinet |
| **Roof Downpipe** | `packages/roof_downpipe_v5.3_PH.gsm` | Fix for the Cadimage Downpipe download with horizontal toe drain and automatic step-over at wall edges |
| **Pool Pro** | `packages/Pool_Pro_v1.25.gsm` | A generic pool builder: rectangular, freeform, or kidney-shaped with configurable depth and coping |

If you only want the objects, download those `.gsm` files from [`packages/`](packages/) and skip the installer. Put them in a folder, then in ArchiCAD open **File > Libraries and Objects > Library Manager**, go to the **Libraries in Project** tab, and **Add** that folder.

## Quick Start

You do not have to build anything. There is an installer on the [Releases](../../releases) page, `GRAPHIHARD TOOLS.exe`, if you would rather download it and run it. The browser and Windows Defender will flag that file and make it difficult to install, because it is not a common installer and it is not signed by a certificate authority. The source code is here, so you can have it reviewed, including by an AI, and build it yourself from the steps further down.

The installer also carries the example JSON files for the planning scheme, the code book, quick links, the checklist and the bench slab list. Use **Export examples**, or the **Examples** button on a tool, and choose the folder where you want to edit them.

1. **Download** the latest `GRAPHIHARD TOOLS.exe` from the [Releases](../../releases) page.
2. **Run** the installer — it auto-detects installed ArchiCAD versions.
3. **Select** the ArchiCAD version from the drop-down.
4. **Click Install** next to each tool or object you want, or use **Install All**.
5. **Restart ArchiCAD** to activate any newly installed add-ons.

### Installing Objects (GDL)

If you used the installer, the GDL objects (`.gsm`) are staged into a managed library folder and registered in your `Default Libraries.xml`. After installing:

1. Open ArchiCAD → **File > Libraries and Objects > Open Object...**
2. Browse to the library folder (shown in the installer details panel) and select the object.
3. To make it permanent: **File > Libraries and Objects > Library Manager** → "Libraries in Project" tab → **Add** → choose the `ArchiCAD Toolkit (AC28)` folder from Recent Libraries.

If you did not use the installer, download the `.gsm` files listed above and add that folder in Library Manager the same way.

## What "install" does

| Plugin type | Staged to | Registered in |
|---|---|---|
| GDL object (`.GDLAPZ` / `.gdl` / `.gsm`) | `%LOCALAPPDATA%\ArchiCAD Toolkit\libraries\AC<ver>\` | that version's `Default Libraries.xml` (a `.bak` backup is kept) |
| Native add-on (`.apx`) | `<ArchiCAD install>\Add-Ons\Local\` | n/a — ArchiCAD loads it at start |

ArchiCAD has no registry entry for GDL files, so the app does the registration in the supported way (library folder in `Default Libraries.xml`) and prints the exact menu steps to import the object.

## Building from Source

### Prerequisites

- **Windows 10/11** (64-bit)
- **Python 3.11+** (for the installer builder)
- **Visual Studio 2022** Community (with C++ workload) — for building the .apx add-ons
- **ArchiCAD 28 DevKit** — for the ArchiCAD API headers and libraries
- **Git**

### Repository Layout

```
├── app.py                  # Installer application (Tkinter GUI + CLI)
├── catalog.json            # Plugin catalog (tools + objects)
├── requirements.txt        # Installer build dependencies
├── make_gdlapz.py          # GDL package builder (source → .GDLAPZ)
├── GRAPHIHARD TOOLS.spec   # PyInstaller build spec
├── packages/               # Packaged tools (.apx) and objects (.gsm)
├── src/                    # Object source files
└── dev/                    # Tool source code (C++ / ArchiCAD DevKit)
    ├── GH_Calculator/
    ├── GH_Formula/
    ├── GH_Trigonometry/
    ├── GH_Benchy/
    ├── GH_PlanningScheme/
    ├── GH_CodeBook/
    ├── GH_Mapping/
    ├── GH_QuickLinks/
    ├── GH_Checklist/
    ├── GH_AudioManager/
    ├── GH_YouTube/
    ├── GH_ModManager/
    ├── GH_XmlEditor/
    └── GH_AI_Render/
```

### Building the Installer (exe)

The installer is a single-file Python application built with PyInstaller.

```bat
:: 1. Install the installer build tools
pip install -r requirements.txt

:: 2. Make sure packages/ contains all .apx and .gsm files
::    (see "Building the .apx add-ons" below)

:: 3. Build
pyinstaller "GRAPHIHARD TOOLS.spec" --clean --noconfirm

:: Output: dist\GRAPHIHARD TOOLS.exe
```

The `.spec` file bundles `catalog.json`, the entire `packages/` directory, and `src/` into a single self-contained executable. No Python installation is required on the target machine. A push that changes the app, the catalog, the packages or the spec also builds this executable on GitHub Actions and publishes it on the Releases page.

### Building the .apx Add-ons

Each add-on in `dev/` follows the ArchiCAD DevKit CMake pattern:

```bat
:: Example: building GH Calculator
cd dev\GH_Calculator

:: First-time configure (creates build/)
cmake -G "Visual Studio 17 2022" -A x64 -T v142 ^
  -D AC_API_DEVKIT_DIR=<path-to-devkit28\Support> ^
  .

:: Build
cmake --build build --config Release

:: Output: build\Release\GHCalculator.apx
:: Copy to packages/ as GHCalculator_28.apx
```

GH Trigonometry builds the same way from `dev\GH_Trigonometry`, and the output is `GHTrigonometry.apx` (copy it to `packages\GHTrigonometry_28.apx`). The built add-on for ArchiCAD 28 is already in `packages\GHTrigonometry_28.apx`, produced with the MSVC v142 toolset (compiler 19.29). Pushing changes under `dev\GH_Trigonometry` runs that Windows build again in GitHub Actions and uploads a fresh copy. The slope maths can be checked without the DevKit:

```bat
g++ -std=c++17 -Wall -Wextra -Werror -o test_gh_trig ^
  dev\GH_Trigonometry\Tests\test_gh_trig.cpp dev\GH_Trigonometry\Src\GHTrig.cpp
```

GH Benchy builds the same way from `dev\GH_Benchy`, and the output is `GHBenchy.apx` (copy it to `packages\GHBenchy_28.apx`). The built add-on for ArchiCAD 28 is already in `packages\GHBenchy_28.apx`. Pushing changes under `dev\GH_Benchy` runs the Windows build again and uploads a fresh copy. The pad, bench and cut and fill sums can be checked without the DevKit:

```bat
g++ -std=c++17 -Wall -Wextra -Werror -o test_gh_bench ^
  dev\GH_Benchy\Tests\test_gh_bench.cpp dev\GH_Benchy\Src\GHBench.cpp
```

GH Planning Scheme, GH Code Book, GH Mapping, GH Quick Links and GH Checklist build together from `dev\GH_PlanningScheme`, `dev\GH_CodeBook`, `dev\GH_Mapping`, `dev\GH_QuickLinks` and `dev\GH_Checklist`. The outputs are `GHPlanningScheme.apx`, `GHCodeBook.apx`, `GHMapping.apx`, `GHQuickLinks.apx` and `GHChecklist.apx`, copied to `packages\` with an `_28` suffix. Those five built add-ons are already in `packages\`. Planning Scheme, Code Book and Quick Links read a JSON file that starts in `C:\ProgramData\GraphiHard` and can be pointed somewhere else with Location or File. The checklist templates start in `C:\ProgramData\GraphiHard\Checklists` and the job copy is `GH Checklist.json` beside the PLN. Pushing those folders runs one Windows build and uploads the five add-ons. The lists, the map links and the checklist ticks can be checked without the DevKit:

```bat
g++ -std=c++17 -Wall -Wextra -Werror -I dev\GH_PlanningScheme\Src -o test_gh_scheme ^
  dev\GH_PlanningScheme\Tests\test_gh_scheme.cpp dev\GH_PlanningScheme\Src\GHScheme.cpp dev\GH_PlanningScheme\Src\GhJson.cpp
g++ -std=c++17 -Wall -Wextra -Werror -I dev\GH_CodeBook\Src -o test_gh_code ^
  dev\GH_CodeBook\Tests\test_gh_code.cpp dev\GH_CodeBook\Src\GHCode.cpp dev\GH_CodeBook\Src\GhJson.cpp
g++ -std=c++17 -Wall -Wextra -Werror -I dev\GH_Mapping\Src -o test_gh_maps ^
  dev\GH_Mapping\Tests\test_gh_maps.cpp dev\GH_Mapping\Src\GHMaps.cpp
g++ -std=c++17 -Wall -Wextra -Werror -I dev\GH_QuickLinks\Src -o test_gh_links ^
  dev\GH_QuickLinks\Tests\test_gh_links.cpp dev\GH_QuickLinks\Src\GHLinks.cpp dev\GH_QuickLinks\Src\GhJson.cpp
g++ -std=c++17 -Wall -Wextra -Werror -I dev\GH_Checklist\Src -o test_gh_check ^
  dev\GH_Checklist\Tests\test_gh_check.cpp dev\GH_Checklist\Src\GHCheck.cpp dev\GH_Checklist\Src\GhJson.cpp
```

> **Note:** After changing any `.rc` resource file or `config.json` version, re-run `cmake .` in the `build/` directory to regenerate `CMakeTarget-VersionInfo.rc`, delete `build/ResourceObjects/*.res` and `build/AddOnResources.stamp`, then rebuild. Stale resource objects will silently relink old labels/versions.

### Building GDL Objects

GDL source files in `src/` are compiled by ArchiCAD on import (there is no standalone compiler). The `.GDLAPZ` package is a plain ZIP:

```bat
python make_gdlapz.py
:: Creates packages\Calculator.GDLAPZ from src\calculator\Calculator.gdl
```

For the .gsm objects (Boundary Pro, Mirror Pro, Roof Downpipe, Pool Pro), the compiled binaries are committed directly in `packages/`.

## Installing on Another Machine

The installer is fully offline and self-contained:

1. Copy `GRAPHIHARD TOOLS.exe` to the target machine (USB, network, etc.).
2. Run it — ArchiCAD versions are auto-detected from `C:\Program Files\GRAPHISOFT\`.
3. Install the tools/objects you need.

No Python, no internet, no admin rights required (the installer writes to the per-user `Add-Ons\Local` folder and the user's library folder).

## Uninstalling

Use the installer's **Uninstall** button per tool, or **Uninstall All**. This removes:
- .apx add-ons from `Add-Ons\Local\`
- .gsm objects from the managed library folder
- Library folder registrations from `Default Libraries.xml` (a `.bak` backup is kept)

## Troubleshooting

| Issue | Fix |
|-------|-----|
| "No ArchiCAD installation detected" | Ensure ArchiCAD 27, 28, 29 or 30 is installed under `C:\Program Files\GRAPHISOFT\` |
| "File locked" during install | Close ArchiCAD and retry |
| Add-on not appearing after install | Restart ArchiCAD |
| Object not in Object tool | Import it via File > Libraries and Objects > Open Object (see instructions above) |
| Stale version label in settings dialog | Rebuild with `cmake .` to regenerate VersionInfo.rc (see note above) |

## License

MIT — see [LICENSE](LICENSE).

## Credits

- Built with the [ArchiCAD API DevKit](https://community.graphisoft.com/t5/ArchiCAD-API-DevKit/ct-p/ArchiCAD-API-DevKit)
- GDL objects: Boundary Pro, Mirror Pro, Pool Pro (custom GDL); Roof Downpipe (edited from Cadimage basic downpipe)
