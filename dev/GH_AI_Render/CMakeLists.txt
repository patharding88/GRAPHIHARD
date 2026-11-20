cmake_minimum_required (VERSION 3.19)

include (Tools/CMakeCommon.cmake)

set_property (GLOBAL PROPERTY USE_FOLDERS ON)
set (AC_API_DEVKIT_DIR "$ENV{AC_API_DEVKIT_DIR}" CACHE PATH "API DevKit directory.")

if (NOT DEFINED AC_VERSION)
    message (FATAL_ERROR "AC_VERSION is not set!")
endif ()

message (STATUS "Archicad Version: ${AC_VERSION}")
SetGlobalCompilerDefinitions (${AC_VERSION})

ReadConfigJson ()
set (AC_ADDON_LANGUAGE "${addOnDefaultLanguage}" CACHE STRING "Add-On language code.")

project (${addOnName}-${AC_VERSION})

set (AC_ADDON_FOR_DISTRIBUTION OFF CACHE BOOL "")

set (AddOnSourcesFolder Src)
set (AddOnResourcesFolder .)

set (PCH_HEADER "Src/GHAIRenderPrecompiledHeader.hpp")

GenerateAddOnProject (CMakeTarget ${AC_VERSION} "${AC_API_DEVKIT_DIR}" ${AddOnSourcesFolder} ${AddOnResourcesFolder} ${AC_ADDON_LANGUAGE} ${addOnDefaultLanguage} ${PCH_HEADER})

# Extra system libraries needed by the AI render engine:
#   winhttp  - HTTPS calls to the AI image APIs
#   shell32  - opening the output folder / result image
#   dbghelp  - minidump writing from the crash handler
#   psapi    - module enumeration in the crash report
# NOTE: GenerateAddOnProject() creates the target literally named
# "CMakeTarget" (pass-by-name, not by reference) — the CMakeTarget
# variable is NOT set in this scope, so use the literal name.
# (winhttp/shell32/dbghelp/psapi are also pulled in via
# #pragma comment(lib) in the sources; the explicit list is belt
# and braces for non-MSVC toolchains.)
# v1.0.12: gdiplus dropped — JPEG encoding now uses WIC (COM-based,
# CoCreateInstance; no import library needed). GDI+ was the proven
# heap-corruption source (SDK ImageCodecInfo 104 B vs runtime 252 B).
if (TARGET CMakeTarget)
    target_link_libraries (CMakeTarget winhttp shell32 dbghelp psapi)
    # Embed the compiler PDB reference (CodeView) so crash dumps can be
    # symbolized. Without /DEBUG the linker drops the PDB even when /Zi
    # is on (Release default) and dumps stay unresolvable.
    target_link_options (CMakeTarget PRIVATE /DEBUG /MAP)
endif ()
