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

set (PCH_HEADER "Src/GHAudioManagerPrecompiledHeader.hpp")

GenerateAddOnProject (CMakeTarget ${AC_VERSION} "${AC_API_DEVKIT_DIR}" ${AddOnSourcesFolder} ${AddOnResourcesFolder} ${AC_ADDON_LANGUAGE} ${addOnDefaultLanguage} ${PCH_HEADER})

# GH Audio Manager polls the Windows Global System Media Transport Controls
# (SMTC) through the C++/WinRT projections shipped inside the Windows SDK:
#   <Kits>\Include\<sdk-version>\cppwinrt\winrt\windows.media.control.h
# The C++/WinRT headers emit /alternatename linker pragmas mapping the
# WINRT_IMPL_* symbols onto the real OS API-set functions
# (RoGetActivationFactory, RoOriginateLanguageException, ...), so the
# target must link the SDK's WindowsApp.lib aggregate import library.
if (MSVC)
    set (_ghAudioSdkDir "")
    if (CMAKE_SYSTEM_VERSION)
        foreach (_ghAudioSdkRoot "C:/Program Files (x86)/Windows Kits/10" "C:/Program Files/Windows Kits/10")
            if (EXISTS "${_ghAudioSdkRoot}/Include/${CMAKE_SYSTEM_VERSION}/cppwinrt/winrt/windows.media.control.h")
                set (_ghAudioSdkDir "${_ghAudioSdkRoot}/Include/${CMAKE_SYSTEM_VERSION}")
                break ()
            endif ()
        endforeach ()
    endif ()
    if (NOT _ghAudioSdkDir)
        file (GLOB _ghAudioSdkDirs
            "C:/Program Files (x86)/Windows Kits/10/Include/10.0.*"
            "C:/Program Files/Windows Kits/10/Include/10.0.*")
        list (SORT _ghAudioSdkDirs ORDER DESCENDING)
        foreach (_ghAudioSdkCandidate ${_ghAudioSdkDirs})
            if (EXISTS "${_ghAudioSdkCandidate}/cppwinrt/winrt/windows.media.control.h")
                # NOTE: capture before break() - foreach break() resets the
                # loop variable back to its pre-loop value in CMake.
                set (_ghAudioSdkDir "${_ghAudioSdkCandidate}")
                break ()
            endif ()
        endforeach ()
    endif ()
    if (NOT _ghAudioSdkDir)
        message (FATAL_ERROR "Windows SDK with C++/WinRT headers (windows.media.control.h) was not found.")
    endif ()
    message (STATUS "C++/WinRT projection headers: ${_ghAudioSdkDir}")
    target_include_directories (CMakeTarget SYSTEM PRIVATE
        ${_ghAudioSdkDir}/cppwinrt
        ${_ghAudioSdkDir}/cppwinrt/winrt)

    # <Kits>\Lib\<sdk-version>\um\x64\WindowsApp.lib for the API-set functions
    # the WINRT_IMPL_* /alternatename pragmas resolve to.
    get_filename_component (_ghAudioSdkVersion "${_ghAudioSdkDir}" NAME)
    get_filename_component (_ghAudioIncludeDir "${_ghAudioSdkDir}" DIRECTORY)
    get_filename_component (_ghAudioSdkRootDir "${_ghAudioIncludeDir}" DIRECTORY)
    set (_ghAudioSdkLibDir "${_ghAudioSdkRootDir}/Lib/${_ghAudioSdkVersion}/um/x64")
    if (EXISTS "${_ghAudioSdkLibDir}")
        message (STATUS "C++/WinRT import library: ${_ghAudioSdkLibDir}/WindowsApp.lib")
        target_link_directories (CMakeTarget PRIVATE ${_ghAudioSdkLibDir})
        target_link_libraries (CMakeTarget WindowsApp.lib)
    else ()
        message (WARNING "Windows SDK Lib directory ${_ghAudioSdkLibDir} not found - WindowsApp.lib will not be linked.")
    endif ()
endif ()
