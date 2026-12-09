#!/usr/bin/env python3
"""
GRAPHIHARD TOOLS
================
An offline ArchiCAD plugin installer for Windows (no login, no subscription,
no cloud). Detects the ArchiCAD versions installed on this machine, shows a
catalog of plugins, and installs / updates / uninstalls the selected ones
into the correct per-version locations:

  * GDL objects (.GDLAPZ / .gdl / .gsm) -> Save to copies the file into
    the library folder the user picks. ArchiCAD is not written to.
  * Native add-ons (.apx)         -> <ArchiCAD install>/Add-Ons/Local/

The UI follows the CI Tools installer conventions:
  * ARCHICAD <version> drop-down in the top right
  * Choose ArchiCAD folder, beside that drop-down, picks the product
    folder (the one with Archicad.exe) or the Graphisoft folder above it
  * one row per tool with its own button:
        Install   -> not installed yet
        Update    -> installed, and a newer version exists in the catalog
        Uninstall -> installed and up to date (row also shows a green check)
        Save to   -> objects only; the user chooses their library folder
  * Install All / Uninstall All in the top right (add-ons only)

Usage:
  python app.py                    # start the GUI
  python app.py --detect           # list detected ArchiCAD versions (JSON)
  python app.py --install ID VER   # install plugin ID into ArchiCAD VER
  python app.py --uninstall ID VER # remove it again
  python app.py --list             # show the catalog
"""
from __future__ import annotations

import json
import os
import re
import shutil
import sys
import xml.etree.ElementTree as ET
from datetime import datetime
from pathlib import Path
from urllib.parse import quote

if getattr(sys, "frozen", False):  # PyInstaller bundle
    APP_ROOT = Path(sys._MEIPASS)
else:
    APP_ROOT = Path(__file__).resolve().parent
DATA_ROOT = Path(os.environ.get("LOCALAPPDATA") or (Path.home() / "AppData" / "Local")) / "ArchiCAD Toolkit"
APPDATA_GI = Path(os.environ.get("APPDATA") or (Path.home() / "AppData" / "Roaming")) / "Graphisoft"

def _program_files_roots() -> list[Path]:
    """Folders that may hold a GRAPHISOFT install, including a 32-bit process on 64-bit Windows."""
    roots: list[Path] = []
    seen: set[str] = set()
    for env in ("PROGRAMW6432", "PROGRAMFILES", "PROGRAMFILES(X86)"):
        value = os.environ.get(env)
        if not value:
            continue
        for name in ("GRAPHISOFT", "Graphisoft"):
            path = Path(value) / name
            key = str(path).lower()
            if key not in seen:
                seen.add(key)
                roots.append(path)
    for fallback in (Path(r"C:\Program Files\GRAPHISOFT"), Path(r"C:\Program Files (x86)\GRAPHISOFT")):
        key = str(fallback).lower()
        if key not in seen:
            seen.add(key)
            roots.append(fallback)
    return roots


AC_ROOTS = _program_files_roots()

LIB_FOLDER_NAME = "ArchiCAD Toolkit"  # managed library folder name suffix
APP_NAME = "GRAPHIHARD TOOLS"
APP_VERSION = "0.4.14"


# --------------------------------------------------------------------------
# Catalog
# --------------------------------------------------------------------------
def load_catalog() -> dict:
    with open(APP_ROOT / "catalog.json", encoding="utf-8") as f:
        return json.load(f)


def find_plugin(catalog: dict, plugin_id: str) -> dict | None:
    for p in catalog.get("plugins", []):
        if p.get("id") == plugin_id:
            return p
    return None


OBJECT_KINDS = ("gdlapz", "gdl", "gsm")


def is_object(plugin: dict) -> bool:
    return plugin.get("kind", "gdlapz") in OBJECT_KINDS


def version_ok(plugin: dict, ver: int) -> bool:
    """True if this plugin has a build for the given ArchiCAD major version."""
    if ver < int(plugin.get("min_version", 0)):
        return False
    if ver > int(plugin.get("max_version", 99)):
        return False
    return True


def apx_package(plugin: dict, ver: int) -> str:
    """Catalog-relative .apx path for a version (files may map 'ac<ver>' keys)."""
    files = plugin.get("files", {})
    return files.get(f"ac{ver}") or files.get("package", "")


# --------------------------------------------------------------------------
# ArchiCAD detection
# --------------------------------------------------------------------------
def archicad_major(name: str) -> int | None:
    """Major version from a folder or registry name such as 'ARCHICAD 28'."""
    match = re.search(r"Archicad[^\d]{0,8}(\d{2})", name, re.I)
    if not match:
        return None
    return int(match.group(1))


def _archicad_exe(folder: Path) -> bool:
    if not folder.is_dir():
        return False
    try:
        for entry in folder.iterdir():
            if entry.is_file() and entry.name.lower() == "archicad.exe":
                return True
    except OSError:
        return False
    return False


def product_folders(path: Path, version_hint: int | None = None) -> list[tuple[int, Path]]:
    """Install folders under path that actually contain Archicad.exe."""
    found: list[tuple[int, Path]] = []
    if path.is_file() and path.name.lower() == "archicad.exe":
        path = path.parent
    if _archicad_exe(path):
        version = archicad_major(path.name) or version_hint
        if version:
            found.append((version, path))
        return found
    if not path.is_dir():
        return found
    try:
        children = sorted(p for p in path.iterdir() if p.is_dir())
    except OSError:
        return found
    for child in children:
        if not _archicad_exe(child):
            continue
        version = archicad_major(child.name) or version_hint or archicad_major(path.name)
        if version:
            found.append((version, child))
    return found


def _is_addons_pick(path: Path) -> bool:
    """True when the picked path is Add-Ons or a folder inside it."""
    return any(part.casefold() == "add-ons" for part in path.parts)


def recognise_archicad_folder(path: Path) -> tuple[list[tuple[int, Path]], str | None]:
    """Product installs in a folder the user picked.

    Accept the product folder when it contains Archicad.exe and its name
    carries the version (Archicad 28). Accept a Graphisoft parent when its
    immediate children are real Archicad NN folders. Add-Ons is rejected.
    The warning is None when at least one install was accepted.
    """
    if path.is_file() and path.name.casefold() == "archicad.exe":
        path = path.parent
    if _is_addons_pick(path):
        return [], (
            "Choose the ArchiCAD folder, the one that contains Archicad.exe. "
            "Add-Ons is not the folder to pick."
        )
    if _archicad_exe(path) and archicad_major(path.name) is None:
        return [], (
            "Archicad.exe is in this folder, but the folder name needs the version, "
            "such as Archicad 28."
        )
    found: list[tuple[int, Path]] = []
    seen: set[int] = set()
    for _version, folder in product_folders(path):
        if _is_addons_pick(folder):
            continue
        version = archicad_major(folder.name)
        if version is None or version in seen:
            continue
        seen.add(version)
        found.append((version, folder))
    found.sort(key=lambda item: item[0])
    if not found:
        return [], (
            "Choose the ArchiCAD folder, the one that contains Archicad.exe. "
            "For example, C:\\Program Files\\Graphisoft\\Archicad 28."
        )
    return found, None


def _manual_archicad_file() -> Path:
    return DATA_ROOT / "manual-archicad.json"


def load_manual_archicad() -> dict:
    """Remembered product folders. No secrets, only paths and a version number."""
    path = _manual_archicad_file()
    empty = {"folders": [], "selected": None}
    if not path.is_file():
        return empty
    try:
        data = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError):
        return empty
    if not isinstance(data, dict):
        return empty
    folders: list[str] = []
    seen: set[str] = set()
    raw_folders = data.get("folders")
    if isinstance(raw_folders, list):
        for item in raw_folders:
            if not isinstance(item, str):
                continue
            text = item.strip()
            if not text:
                continue
            key = os.path.normcase(os.path.normpath(text))
            if key in seen:
                continue
            seen.add(key)
            folders.append(text)
    selected = data.get("selected")
    if isinstance(selected, bool) or not isinstance(selected, int):
        selected = None
    return {"folders": folders, "selected": selected}


def remember_archicad_folders(folders: list[Path], selected: int | None) -> None:
    """Add product folders to the local list and remember which version is selected."""
    current = load_manual_archicad()
    merged: list[str] = []
    seen: set[str] = set()
    for item in list(current["folders"]) + [str(folder) for folder in folders]:
        text = item.strip()
        if not text:
            continue
        key = os.path.normcase(os.path.normpath(text))
        if key in seen:
            continue
        seen.add(key)
        merged.append(text)
    payload: dict = {"folders": merged}
    if selected is not None:
        payload["selected"] = int(selected)
    elif current.get("selected") is not None:
        payload["selected"] = current["selected"]
    path = _manual_archicad_file()
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")


def _registry_install_paths() -> list[tuple[str, int | None]]:
    """Install paths recorded by the ArchiCAD setup, including custom drives."""
    try:
        import winreg
    except ImportError:
        return []
    paths: list[tuple[str, int | None]] = []
    path_names = {
        "installlocation", "installpath", "installationfolder", "installdir",
        "lastinstalldir", "applicationpath",
    }

    def remember(raw: str, hint: int | None) -> None:
        text = str(raw).strip().strip('"')
        if text and re.search(r"[A-Za-z]:\\|\\\\", text):
            paths.append((text, hint))

    def walk(key, hint: int | None, depth: int) -> None:
        if depth > 4:
            return
        index = 0
        while True:
            try:
                name, value, kind = winreg.EnumValue(key, index)
            except OSError:
                break
            index += 1
            if kind in (winreg.REG_SZ, winreg.REG_EXPAND_SZ) and (name.lower() in path_names or re.search(r"archicad", str(value), re.I)):
                remember(value, hint or archicad_major(name))
        index = 0
        while True:
            try:
                sub_name = winreg.EnumKey(key, index)
            except OSError:
                break
            index += 1
            try:
                with winreg.OpenKey(key, sub_name) as sub:
                    walk(sub, hint or archicad_major(sub_name), depth + 1)
            except OSError:
                continue

    for hive in (winreg.HKEY_LOCAL_MACHINE, winreg.HKEY_CURRENT_USER):
        for view in (getattr(winreg, "KEY_WOW64_64KEY", 0), getattr(winreg, "KEY_WOW64_32KEY", 0)):
            for base in (r"SOFTWARE\Graphisoft", r"SOFTWARE\GRAPHISOFT"):
                try:
                    with winreg.OpenKey(hive, base, 0, winreg.KEY_READ | view) as key:
                        walk(key, None, 0)
                except OSError:
                    continue
            try:
                with winreg.OpenKey(hive, r"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall", 0, winreg.KEY_READ | view) as uninstall:
                    index = 0
                    while True:
                        try:
                            sub_name = winreg.EnumKey(uninstall, index)
                        except OSError:
                            break
                        index += 1
                        try:
                            with winreg.OpenKey(uninstall, sub_name) as sub:
                                display, _ = winreg.QueryValueEx(sub, "DisplayName")
                                if not re.search(r"archicad", str(display), re.I):
                                    continue
                                hint = archicad_major(str(display))
                                for value_name in ("InstallLocation", "InstallPath"):
                                    try:
                                        remember(winreg.QueryValueEx(sub, value_name)[0], hint)
                                    except OSError:
                                        continue
                        except OSError:
                            continue
            except OSError:
                continue
    return paths


def addon_button_text(status: str, plugin: dict, ac: dict | None) -> str:
    """Row button. N/A used to hide whether ArchiCAD was missing or the wrong version."""
    labels = {"Not installed": "Install", "Update": "Update", "Installed": "Uninstall"}
    if status in labels:
        return labels[status]
    if ac is None:
        return "No ArchiCAD"
    if not version_ok(plugin, ac["version"]):
        lo = plugin.get("min_version", "?")
        hi = plugin.get("max_version", lo)
        if str(lo) == str(hi):
            return f"AC {lo} only"
        return f"AC {lo}-{hi}"
    return "Missing file"


def unavailable_detail(plugin: dict, ac: dict | None) -> str:
    if ac is None:
        return ("ArchiCAD was not found under Program Files or in the Windows install list. "
                "Choose ArchiCAD folder and pick the folder that contains Archicad.exe, "
                "for example C:\\Program Files\\Graphisoft\\Archicad 28.")
    if not version_ok(plugin, ac["version"]):
        lo = plugin.get("min_version", "?")
        hi = plugin.get("max_version", lo)
        span = str(lo) if str(lo) == str(hi) else f"{lo} to {hi}"
        return (f"{plugin.get('name', 'This add-on')} in this installer is built for ArchiCAD {span}. "
                f"This computer is using {ac.get('label', 'another version')}.")
    pkg = ""
    if plugin.get("kind") == "apx":
        pkg = apx_package(plugin, ac["version"])
    else:
        pkg = plugin.get("files", {}).get("package", "")
    return (f"The add-on file is missing from this installer ({pkg}). "
            "Windows Defender sometimes removes it after the installer opens. Download the installer again.")


def _install_record(ver: int, folder: Path) -> dict:
    """One ArchiCAD install. Add-Ons paths are derived from the product folder."""
    ac = {
        "version": ver,
        "label": f"ArchiCAD {ver}",
        "folder": str(folder),
        "full_version": f"{ver}.0",
        "libraries_xml": None,
        "addons": str(folder / "Add-Ons"),
        "addons_local": str(folder / "Add-Ons" / "Local"),
        "writable_addons": None,
    }
    # per-version data folder: %APPDATA%\Graphisoft\Archicad <ver>.x.y ...
    if APPDATA_GI.is_dir():
        for df in sorted(APPDATA_GI.iterdir()):
            if df.is_dir() and re.match(rf"Archicad {ver}\.[\d.]+", df.name, re.I):
                ac["full_version"] = df.name.replace("Archicad ", "").strip()
                xml = df / "Default Libraries.xml"
                if xml.exists():
                    ac["libraries_xml"] = str(xml)
                break
    # prefer the per-user Local add-on folder; fall back to Add-Ons root
    local = Path(ac["addons_local"])
    try:
        local.mkdir(parents=True, exist_ok=True)
        probe = local / ".writetest"
        probe.write_text("x")
        probe.unlink()
        ac["writable_addons"] = ac["addons_local"]
    except OSError:
        try:
            probe2 = Path(ac["addons"]) / ".writetest"
            probe2.write_text("x")
            probe2.unlink()
            ac["writable_addons"] = ac["addons"]
        except OSError:
            ac["writable_addons"] = None
    return ac


def detect_archicads() -> list[dict]:
    """Find real ArchiCAD installations, then add any folder the user has chosen.

    Automatic detection (Program Files, PROGRAMW6432, the Windows install list)
    stays. A remembered folder is added. When it is the same version as one
    already found, that version keeps the folder the user chose.
    """
    by_version: dict[int, dict] = {}
    candidates: list[tuple[int, Path]] = []
    for root in AC_ROOTS:
        candidates.extend(product_folders(root))
    for raw, hint in _registry_install_paths():
        candidates.extend(product_folders(Path(raw), hint))
    for ver, folder in candidates:
        if ver not in by_version:
            by_version[ver] = _install_record(ver, folder)
    for raw in load_manual_archicad()["folders"]:
        installs, warning = recognise_archicad_folder(Path(raw))
        if warning:
            continue
        for ver, folder in installs:
            by_version[ver] = _install_record(ver, folder)
    found = list(by_version.values())
    found.sort(key=lambda a: a["version"])
    return found


# --------------------------------------------------------------------------
# Default Libraries.xml registration
# --------------------------------------------------------------------------
def _location_url(folder: str) -> str:
    p = folder.replace("\\", "/")
    if p[2:3] == ":":
        p = p[:2] + p[2:].replace(":", "")
    return "lan.flat:///" + quote(p, safe="/:")


def _xml_entries(xml_path: Path) -> list[str]:
    root = ET.parse(xml_path)
    node = root.find("LibraryLocationsList")
    if node is None:
        return []
    return [el.text.strip() for el in node.findall("LibraryLocations") if el.text]


def register_library_folder(ac: dict, folder: str, log=print) -> str | None:
    """Register `folder` in the version's Default Libraries.xml (backup kept)."""
    xml = ac.get("libraries_xml")
    if not xml:
        log(f"  [skip] no Default Libraries.xml found for ArchiCAD {ac['version']}")
        return None
    xml_path = Path(xml)
    url = _location_url(folder)
    existing = _xml_entries(xml_path)
    if url in existing:
        log(f"  [ok] library folder already registered in {xml_path.name}")
        return url
    backup = xml_path.with_suffix(".xml.bak")
    if not backup.exists():
        shutil.copy2(xml_path, backup)
        log(f"  [ok] backup written: {backup.name}")
    root = ET.parse(xml_path)
    node = root.find("LibraryLocationsList")
    if node is None:
        node = ET.SubElement(root, "LibraryLocationsList")
    el = ET.SubElement(node, "LibraryLocations")
    el.text = url
    root.write(xml_path, encoding="utf-8", xml_declaration=True)
    log(f"  [ok] registered library folder: {folder}")
    return url


def unregister_library_folder(ac: dict, folder: str, log=print) -> None:
    xml = ac.get("libraries_xml")
    if not xml:
        return
    xml_path = Path(xml)
    url = _location_url(folder)
    root = ET.parse(xml_path)
    node = root.find("LibraryLocationsList")
    if node is None:
        return
    for el in list(node.findall("LibraryLocations")):
        if el.text and el.text.strip() == url:
            node.remove(el)
    root.write(xml_path, encoding="utf-8", xml_declaration=True)
    log(f"  [ok] removed library folder registration from {xml_path.name}")


# --------------------------------------------------------------------------
# Install state - records the installed version of each plugin so the UI
# can show Installed / Update / Uninstall per row
# --------------------------------------------------------------------------
def lib_folder_for(ac: dict) -> Path:
    return DATA_ROOT / "libraries" / f"AC{ac['version']}"


def _state_file(ac: dict) -> Path:
    return lib_folder_for(ac) / ".graphihard" / "state.json"


def _load_state(ac: dict) -> dict:
    f = _state_file(ac)
    if f.exists():
        try:
            return json.loads(f.read_text(encoding="utf-8"))
        except (json.JSONDecodeError, OSError):
            return {}
    return {}


def _save_state(ac: dict, state: dict) -> None:
    f = _state_file(ac)
    if state:
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_text(json.dumps(state, indent=2), encoding="utf-8")
    elif f.exists():
        f.unlink()


def _ver_tuple(s) -> tuple:
    try:
        parts = [int(x) for x in str(s).split(".") if x.strip().isdigit()]
        return tuple(parts) or (0,)
    except Exception:
        return (0,)


def _is_present(plugin: dict, ac: dict) -> bool:
    """Are the staged files of this plugin present for this AC version?"""
    kind = plugin.get("kind", "gdlapz")
    if kind in ("gdlapz", "gdl", "gsm"):
        dest = lib_folder_for(ac)
        return (dest / plugin.get("target_name", "package")).exists()
    src = APP_ROOT / plugin.get("files", {}).get("package", "")
    for cand in (ac.get("addons_local"), ac.get("addons")):
        if cand and (Path(cand) / src.name).exists():
            return True
    return False


def installed_version(plugin: dict, ac: dict) -> str | None:
    """Recorded installed version of plugin on this AC version, or None."""
    state = _load_state(ac)
    entry = state.get(plugin["id"])
    if entry and entry.get("version"):
        return entry["version"]
    if _is_present(plugin, ac):
        # legacy install (files staged before state tracking existed)
        v = plugin.get("version")
        if v:
            state[plugin["id"]] = {"version": v, "installed_at": "migrated (pre state tracking)"}
            _save_state(ac, state)
        return v
    return None


# --------------------------------------------------------------------------
# Install / uninstall
# --------------------------------------------------------------------------
def _locked_by_archicad(path: str) -> bool:
    """True if a running Archicad process has `path` loaded as a module.

    Deleting a file that another process has mapped as an image (a loaded
    .apx) fails on Windows — usually with ERROR_ACCESS_DENIED (5), sometimes
    ERROR_SHARING_VIOLATION (32) — so the winerror alone can't tell a file
    lock apart from a real permission problem. Check the modules instead.
    """
    if sys.platform != "win32":
        return False
    import ctypes
    from ctypes import wintypes

    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    psapi = ctypes.WinDLL("psapi", use_last_error=True)
    PROCESS_QUERY_LIMITED_INFORMATION = 0x1000
    TH32CS_SNAPMODULE = 0x00000008
    TH32CS_SNAPMODULE32 = 0x00000010

    class MODULEENTRY32W(ctypes.Structure):
        _fields_ = [
            ("dwSize", wintypes.DWORD), ("th32ModuleID", wintypes.DWORD),
            ("th32ProcessID", wintypes.DWORD), ("GlblcntUsage", wintypes.DWORD),
            ("ProccntUsage", wintypes.DWORD), ("modBaseAddr", ctypes.c_void_p),
            ("modBaseSize", wintypes.DWORD), ("hModule", wintypes.HMODULE),
            ("szModule", ctypes.c_wchar * 256), ("szExePath", ctypes.c_wchar * 260),
        ]

    # all process IDs
    arr = (wintypes.DWORD * 8192)()
    needed = wintypes.DWORD()
    if not psapi.EnumProcesses(arr, ctypes.sizeof(arr), ctypes.byref(needed)):
        return False
    pids = list(arr[: needed.value // 4])

    # keep the ArchiCAD ones
    archi_pids = []
    for pid in pids:
        if pid == 0:
            continue
        h = k32.OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, False, pid)
        if not h:
            continue
        try:
            buf = ctypes.create_unicode_buffer(1024)
            n = wintypes.DWORD(1024)
            if k32.QueryFullProcessImageNameW(h, 0, buf, ctypes.byref(n)) and \
               buf.value.lower().endswith("archicad.exe"):
                archi_pids.append(pid)
        finally:
            k32.CloseHandle(h)

    low = str(path).lower()
    for pid in archi_pids:
        snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid)
        if snap == ctypes.c_void_p(-1).value or not snap:
            continue
        try:
            me = MODULEENTRY32W()
            me.dwSize = ctypes.sizeof(MODULEENTRY32W)
            if k32.Module32FirstW(snap, ctypes.byref(me)):
                while True:
                    if me.szExePath.lower() == low:
                        return True
                    nxt = MODULEENTRY32W()
                    nxt.dwSize = ctypes.sizeof(MODULEENTRY32W)
                    if not k32.Module32NextW(snap, ctypes.byref(nxt)):
                        break
                    me = nxt
        finally:
            k32.CloseHandle(snap)
    return False


def _lock_error(e: PermissionError, path: Path, label: str) -> str | None:
    """If `e` looks like a file lock (not just missing admin rights), return a
    user-facing message; otherwise None."""
    we = getattr(e, "winerror", None)
    if we not in (5, 32):
        return None
    if we == 32 or _locked_by_archicad(str(path)):
        return (f"{label} appears to be running and has locked the file — "
                f"close {label}, then try again")
    return None


def stage_gdl(plugin: dict, ac: dict, log=print) -> Path:
    dest = lib_folder_for(ac)
    dest.mkdir(parents=True, exist_ok=True)
    files = plugin.get("files", {})
    if "package" in files:
        src = APP_ROOT / files["package"]
        dst = dest / plugin.get("target_name", Path(files["package"]).name)
        shutil.copy2(src, dst)
        log(f"  [ok] copied package -> {dst}")
    if "source" in files:
        src = APP_ROOT / files["source"]
        dst = dest / Path(files["source"]).name
        shutil.copy2(src, dst)
        log(f"  [ok] copied GDL source -> {dst}")
    return dest


def save_object(plugin: dict, dest: Path) -> dict:
    """Copy an object into the library folder the user chose."""
    dest.mkdir(parents=True, exist_ok=True)
    files = plugin.get("files", {})
    written: list[str] = []
    missing: list[str] = []
    if "package" in files:
        src = APP_ROOT / files["package"]
        if not src.is_file():
            missing.append(files["package"])
        else:
            target = dest / plugin.get("target_name", src.name)
            shutil.copy2(src, target)
            written.append(str(target))
    if "source" in files:
        src = APP_ROOT / files["source"]
        if not src.is_file():
            missing.append(files["source"])
        else:
            target = dest / src.name
            shutil.copy2(src, target)
            written.append(str(target))
    if not written:
        return {"ok": False, "error": "object file missing: " + ", ".join(missing)}
    name = plugin.get("name", "object")
    return {
        "ok": True,
        "written": written,
        "instructions": [
            f"Saved {name} into {dest}.",
            "In ArchiCAD open File > Libraries and Objects > Library Manager.",
            "On the Libraries in Project tab, choose Add and pick that folder.",
        ],
    }


def export_examples(dest: Path, plugin_id: str | None = None) -> dict:
    """Copy the example JSON files to a folder the user can edit."""
    dest.mkdir(parents=True, exist_ok=True)
    written: list[str] = []
    missing: list[str] = []
    for plugin in load_catalog().get("plugins", []):
        if plugin_id and plugin.get("id") != plugin_id:
            continue
        for rel in plugin.get("examples") or []:
            src = APP_ROOT / rel
            if not src.is_file():
                missing.append(rel)
                continue
            target = dest / src.name
            shutil.copy2(src, target)
            written.append(str(target))
    if not written and not missing:
        return {"ok": False, "error": "this tool has no example JSON"}
    if missing and not written:
        return {"ok": False, "error": "example file missing: " + ", ".join(missing)}
    return {"ok": True, "written": written, "missing": missing}


def install_plugin(plugin_id: str, ac: dict, log=print) -> dict:
    """Install (or update) one plugin for one ArchiCAD version."""
    cat = load_catalog()
    plugin = find_plugin(cat, plugin_id)
    if plugin is None:
        return {"ok": False, "error": f"unknown plugin id: {plugin_id}"}
    ver = ac["version"]
    if not version_ok(plugin, ver):
        lo = int(plugin.get("min_version", 0))
        hi = plugin.get("max_version")
        rng = f"ArchiCAD {lo}+" if not hi else f"ArchiCAD {lo}-{hi}"
        return {"ok": False, "error": f"only available for {rng} on this machine (selected ArchiCAD {ver})"}

    kind = plugin.get("kind", "gdlapz")
    result: dict = {"ok": True, "steps": [], "instructions": []}

    def logstep(msg: str) -> None:
        result["steps"].append(msg)
        log(msg)

    if kind in ("gdlapz", "gdl", "gsm"):
        dest = stage_gdl(plugin, ac, logstep)
        register_library_folder(ac, str(dest), logstep)
        result["dest"] = str(dest)
        st = _load_state(ac)
        st[plugin["id"]] = {
            "version": plugin.get("version", "1.0"),
            "installed_at": datetime.now().isoformat(timespec="seconds"),
        }
        _save_state(ac, st)
        result["instructions"] = [
            f"Open {ac['label']}.",
            "Menu: File > Libraries and Objects > Open Object ...",
            f"Browse to {dest} and select " + plugin.get("target_name", "Calculator.GDLAPZ"),
            "The object is imported; find it in the Object tool by typing its name "
            f"({plugin['name']}).",
            "To make it permanent for this version: File > Libraries and Objects > "
            "Library Manager > 'Libraries in Project' tab > Add > choose the "
            f"'{LIB_FOLDER_NAME} (AC{ver})' folder from Recent Libraries.",
        ]
    elif kind == "apx":
        pkg = apx_package(plugin, ver)
        if not pkg:
            return {"ok": False, "error": f"no .apx build in the catalog for ArchiCAD {ver}"}
        src = APP_ROOT / pkg
        if not src.exists():
            return {"ok": False, "error": f"package file missing: {src}"}
        target_dir = ac.get("writable_addons")
        if not target_dir:
            return {"ok": False, "error": "no writable Add-Ons folder found (run as admin or check permissions)"}
        plugin_dir = Path(target_dir) / plugin["name"]
        dst = plugin_dir / src.name
        try:
            plugin_dir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(src, dst)
        except PermissionError as e:
            if getattr(e, "winerror", None) == 32:
                return {"ok": False, "error": f"{ac['label']} appears to be running and has locked the add-on file — close it, then install again"}
            return {"ok": False, "error": f"permission denied copying to {plugin_dir} (try running as administrator)"}
        except OSError as e:
            return {"ok": False, "error": f"copy failed: {e}"}
        result["dest"] = str(dst)
        logstep(f"  [ok] copied add-on -> {dst}")
        st = _load_state(ac)
        st[plugin["id"]] = {
            "version": plugin.get("version", "1.0"),
            "installed_at": datetime.now().isoformat(timespec="seconds"),
        }
        _save_state(ac, st)
        result["instructions"] = [f"Restart {ac['label']} to activate the add-on."]
    else:
        return {"ok": False, "error": f"unsupported plugin kind: {kind}"}
    return result


def uninstall_plugin(plugin_id: str, ac: dict, log=print) -> dict:
    cat = load_catalog()
    plugin = find_plugin(cat, plugin_id)
    if plugin is None:
        return {"ok": False, "error": f"unknown plugin id: {plugin_id}"}
    result: dict = {"ok": True, "steps": []}
    ver = ac["version"]

    def logstep(msg: str) -> None:
        result["steps"].append(msg)
        log(msg)

    kind = plugin.get("kind", "gdlapz")
    if kind in ("gdlapz", "gdl", "gsm"):
        dest = lib_folder_for(ac)
        removed = []
        if dest.is_dir():
            for f in plugin.get("files", {}):
                name = plugin.get("target_name", "package") if f == "package" else Path(plugin["files"][f]).name
                p = dest / name
                if p.exists():
                    try:
                        p.unlink()
                    except PermissionError as e:
                        msg = _lock_error(e, p, ac["label"])
                        if msg:
                            return {"ok": False, "error": msg}
                        return {"ok": False, "error": f"permission denied removing {p} (try running as administrator)"}
                    removed.append(str(p))
            logstep(f"  [ok] removed staged files: {', '.join(Path(r).name for r in removed) or '(none)'}")
            if dest.is_dir():
                leftovers = [x for x in dest.iterdir()]
                if not leftovers:
                    try:
                        dest.rmdir()
                        logstep(f"  [ok] removed empty library folder: {dest}")
                    except OSError:
                        pass
        st = _load_state(ac)
        if st.pop(plugin["id"], None) is not None:
            _save_state(ac, st)
        unregister_library_folder(ac, str(dest), logstep)
    elif kind == "apx":
        name = Path(apx_package(plugin, ver)).name
        for base in (Path(ac.get("addons_local", "")), Path(ac.get("addons", ""))):
            if not base:
                continue
            for p in (base / plugin["name"] / name, base / name):
                if p.exists():
                    try:
                        p.unlink()
                    except PermissionError as e:
                        msg = _lock_error(e, p, ac["label"])
                        if msg:
                            return {"ok": False, "error": msg}
                        return {"ok": False, "error": f"permission denied removing {p} (try running as administrator)"}
                    logstep(f"  [ok] removed add-on: {p}")
                    d = p.parent
                    if d != base and not any(d.iterdir()):
                        try:
                            d.rmdir()
                            logstep(f"  [ok] removed empty folder: {d}")
                        except OSError:
                            pass
        st = _load_state(ac)
        if st.pop(plugin["id"], None) is not None:
            _save_state(ac, st)
    return result


def plugin_status(plugin: dict, ac: dict) -> str:
    """'Not installed' | 'Installed' | 'Update' | 'Unavailable'"""
    if not version_ok(plugin, ac["version"]):
        return "Unavailable"
    if plugin.get("kind") in ("apx",):
        pkg = apx_package(plugin, ac["version"])
    else:
        pkg = plugin.get("files", {}).get("package", "")
    if not pkg or not (APP_ROOT / pkg).exists():
        return "Unavailable"
    cur = installed_version(plugin, ac)
    if cur is None:
        return "Not installed"
    if _ver_tuple(plugin.get("version", "0")) > _ver_tuple(cur):
        return "Update"
    return "Installed"


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------
def cli(argv: list[str]) -> int:
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    cmd = argv[0]
    if cmd == "--detect":
        print(json.dumps(detect_archicads(), indent=2))
        return 0
    if cmd == "--list":
        print(json.dumps(load_catalog(), indent=2))
        return 0
    if cmd in ("--install", "--uninstall"):
        if len(argv) < 3:
            print(f"usage: app.py {cmd} <plugin-id> <ac-version>", file=sys.stderr)
            return 2
        pid, ver = argv[1], int(argv[2])
        acs = [a for a in detect_archicads() if a["version"] == ver]
        if not acs:
            print(f"ArchiCAD {ver} not found on this machine", file=sys.stderr)
            return 1
        ac = acs[0]
        res = (install_plugin(pid, ac) if cmd == "--install" else uninstall_plugin(pid, ac))
        print(json.dumps(res, indent=2))
        return 0 if res.get("ok") else 1
    print(f"unknown command: {cmd}", file=sys.stderr)
    return 2


# --------------------------------------------------------------------------
# GUI - CI Tools installer style
# --------------------------------------------------------------------------
def gui() -> None:
    import tkinter as tk
    from tkinter import ttk, messagebox, filedialog

    try:
        from PIL import Image, ImageDraw, ImageTk
    except ImportError:
        Image = ImageDraw = ImageTk = None

    COL_BG, COL_ROW = "#f4f5f6", "#ffffff"
    COL_TEXT, COL_SUB = "#1f2328", "#6b7280"
    COL_ACCENT, COL_CHECK, COL_LINE = "#d97706", "#15803d", "#e5e7eb"

    def make_icon(kind: str, installed: bool, size: int = 40):
        if Image is None:
            return None
        img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        d = ImageDraw.Draw(img)
        if kind == "calculator":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            d.rectangle([5, 5, size - 6, size - 14], outline=(170, 175, 180, 255), width=1)
            btn = (255, 237, 213, 255) if installed else (205, 209, 214, 255)
            for r in range(2):
                for c in range(3):
                    w = (size - 15) // 3
                    x0 = 7 + c * w
                    y0 = size - 12 + r * 5
                    d.rectangle([x0, y0, x0 + w - 2, y0 + 3], fill=btn)
        elif kind == "formula":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            d.rectangle([size // 2 - 9, size // 2 - 6, size // 2 + 9, size // 2 - 3], fill=bar)
            d.rectangle([size // 2 - 9, size // 2 + 3, size // 2 + 9, size // 2 + 6], fill=bar)
        elif kind == "trigonometry":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            # rise, run and the slope between them
            d.line([9, size - 11, 9, 11], fill=bar, width=2)
            d.line([9, size - 11, size - 10, size - 11], fill=bar, width=2)
            d.line([9, 11, size - 10, size - 11], fill=bar, width=2)
        elif kind == "benchy":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            # site outline with the pad sitting inside it
            d.rectangle([8, 9, size - 9, size - 10], outline=bar, width=2)
            d.rectangle([14, 16, size - 16, size // 2 + 2], outline=bar, width=2)
        elif kind == "planningscheme":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            for i, inset in enumerate((8, 14, 14)):
                y = 10 + i * 8
                d.line([inset, y, size - 10, y], fill=bar, width=2)
        elif kind == "codebook":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            d.rectangle([10, 8, size - 11, size - 9], outline=bar, width=2)
            d.line([size // 2, 8, size // 2, size - 9], fill=bar, width=2)
        elif kind == "mapping":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            d.polygon([size // 2, 8, size // 2 + 7, size // 2, size // 2, size - 8, size // 2 - 7, size // 2], outline=bar)
        elif kind == "quicklinks":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            for c in range(5):
                x = 6 + c * 6
                d.rectangle([x, size // 2 - 4, x + 4, size // 2 + 2], outline=bar)
        elif kind == "checklist":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            d.rectangle([8, 10, 16, 18], outline=bar, width=2)
            d.line([9, 18, 14, 24], fill=bar, width=2)
            d.line([14, 24, 22, 10], fill=bar, width=2)
            d.line([26, 16, size - 8, 16], fill=bar, width=2)
            d.line([26, 24, size - 8, 24], fill=bar, width=2)
        elif kind == "audio":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            # music note: filled head, stem, flag
            d.ellipse([size // 3, size // 2 + 1, size // 3 + 8, size // 2 + 7], fill=bar)
            d.line([size // 3 + 8, size // 2 + 3, size // 3 + 8, size // 4], fill=bar, width=2)
            d.line([size // 3 + 8, size // 4, size // 3 + 15, size // 4 + 5], fill=bar, width=2)
        elif kind == "youtube":
            frame = (200, 16, 46, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=7, outline=frame, width=2)
            tri = (214, 0, 0, 255) if installed else (120, 126, 133, 255)
            d.polygon([size * 9 // 25, size * 13 // 40,
                       size * 2 // 3, size // 2,
                       size * 9 // 25, size * 17 // 25], fill=tri)
        elif kind == "mods":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            # folder body
            d.rectangle([5, size // 3, size - 6, size - 7], outline=frame, width=2)
            # folder tab
            d.rectangle([5, size // 3 - 4, size // 2, size // 3], outline=frame, width=2)
            # puzzle notch: little circle + stem (mod piece)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            d.ellipse([size // 2 - 4, size // 2 - 4, size // 2 + 4, size // 2 + 4], fill=bar)
        elif kind == "xmleditor":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            # </> code glyph: left angle bracket, slash, right angle bracket
            d.line([size * 13 // 28, size // 3, size * 9 // 28, size // 2, size * 13 // 28, size * 2 // 3], fill=bar, width=2)
            d.line([size * 17 // 28, size * 2 // 3, size * 21 // 28, size // 3], fill=bar, width=2)
            d.line([size * 25 // 28, size // 3, size * 29 // 28, size // 2, size * 25 // 28, size * 2 // 3], fill=bar, width=2)
        elif kind == "airender":
            frame = (217, 119, 6, 255) if installed else (90, 100, 110, 255)
            d.rounded_rectangle([2, 2, size - 3, size - 3], radius=5, outline=frame, width=2)
            bar = (217, 119, 6, 255) if installed else (120, 126, 133, 255)
            # AI sparkle: 4-point star
            cx, cy = size // 2, size // 2
            d.polygon([cx, cy - 8, cx + 3, cy - 3, cx + 8, cy, cx + 3, cy + 3,
                       cx, cy + 8, cx - 3, cy + 3, cx - 8, cy, cx - 3, cy - 3], fill=bar)
        else:
            d.ellipse([1, 1, size - 2, size - 2], fill=(225, 228, 232, 255))
            d.line([size / 2, size / 4, size / 2, size * 3 / 4], fill=(120, 126, 133, 255), width=3)
            d.line([size / 4, size / 2, size * 3 / 4, size / 2], fill=(120, 126, 133, 255), width=3)
        return ImageTk.PhotoImage(img)

    root = tk.Tk()
    root.title(APP_NAME)
    root.geometry("900x620")
    root.minsize(760, 460)
    root.configure(bg=COL_BG)
    root.option_add("*Font", ("Segoe UI", 10))

    acs = detect_archicads()
    remembered = load_manual_archicad()
    plugins = load_catalog()["plugins"]
    status_var = tk.StringVar(value="")
    details_visible = False

    # ---------- header ----------
    hdr = tk.Frame(root, bg=COL_BG)
    hdr.pack(fill="x", padx=18, pady=(14, 4))
    left = tk.Frame(hdr, bg=COL_BG)
    left.pack(side="left", fill="x", expand=True)
    tk.Label(left, text=APP_NAME, bg=COL_BG, fg=COL_TEXT,
             font=("Segoe UI", 15, "bold")).pack(anchor="w")
    sub = tk.Label(left, text="Welcome to the GraphiHard Tools installer - fully offline.",
                   bg=COL_BG, fg=COL_SUB, font=("Segoe UI", 9))
    sub.pack(anchor="w")
    right = tk.Frame(hdr, bg=COL_BG)
    right.pack(side="right")
    choose_btn = tk.Button(right, text="Choose ArchiCAD folder", relief="solid", bd=1,
                           bg="#fdfdfe", padx=10)
    choose_btn.pack(side="left", padx=(0, 10))
    tk.Label(right, text="ARCHICAD", bg=COL_BG, fg=COL_TEXT,
             font=("Segoe UI", 10, "bold")).pack(side="left")
    preferred = remembered.get("selected")
    if not isinstance(preferred, int) or not any(a["version"] == preferred for a in acs):
        preferred = acs[0]["version"] if acs else 0
    sel_ver = tk.IntVar(value=preferred)
    version_box = ttk.Combobox(right, state="readonly", width=6,
                               textvariable=sel_ver,
                               values=[a["version"] for a in acs])
    version_box.pack(side="left", padx=(8, 0))

    def sel_ac() -> dict | None:
        try:
            v = int(sel_ver.get())
        except (tk.TclError, ValueError):
            return None
        return next((a for a in acs if a["version"] == v), None)

    # ---------- all-actions row ----------
    act = tk.Frame(root, bg=COL_BG)
    act.pack(fill="x", padx=18, pady=(0, 8))

    # ---------- tool list (scrollable rows) ----------
    wrap = tk.Frame(root, bg=COL_ROW, relief="solid", bd=1)
    wrap.pack(fill="both", expand=True, padx=18, pady=(0, 8))
    canvas = tk.Canvas(wrap, bg=COL_ROW, highlightthickness=0)
    scroll = ttk.Scrollbar(wrap, orient="vertical", command=canvas.yview)
    canvas.configure(yscrollcommand=scroll.set)
    scroll.pack(side="right", fill="y")
    canvas.pack(side="left", fill="both", expand=True)
    inner = tk.Frame(canvas, bg=COL_ROW)
    win_id = canvas.create_window((0, 0), window=inner, anchor="nw")
    inner.bind("<Configure>", lambda e: canvas.configure(scrollregion=canvas.bbox("all")))
    canvas.bind("<Configure>", lambda e: canvas.itemconfigure(win_id, width=e.width))

    def on_wheel(ev):
        if getattr(ev, "num", None) == 4:
            canvas.yview_scroll(-2, "units")
        elif getattr(ev, "num", None) == 5:
            canvas.yview_scroll(2, "units")
        else:
            canvas.yview_scroll(-int(ev.delta / 120) * 2, "units")

    canvas.bind_all("<MouseWheel>", on_wheel)
    canvas.bind_all("<Button-4>", on_wheel)
    canvas.bind_all("<Button-5>", on_wheel)

    # ---------- status bar + details ----------
    bar = tk.Frame(root, bg=COL_ROW, relief="solid", bd=1)
    bar.pack(fill="x", padx=18, pady=(0, 10))
    tk.Label(bar, textvariable=status_var, anchor="w", bg=COL_ROW, fg=COL_SUB,
             font=("Segoe UI", 9)).pack(side="left", fill="x", expand=True, padx=8, pady=4)

    details = tk.Frame(root, bg="#1e1e1e")
    details_text = tk.Text(details, height=5, bg="#1e1e1e", fg="#d4d4d4", relief="flat",
                           font=("Consolas", 9), wrap="word", insertbackground="#d4d4d4")
    details_text.pack(fill="x", padx=6, pady=6)

    def show_details(lines: list[str]) -> None:
        nonlocal details_visible
        details_text.delete("1.0", "end")
        details_text.insert("1.0", "\n".join(lines))
        details.pack(fill="x", padx=18, pady=(0, 4))
        details_btn.config(text="Hide details \u25be")
        details_visible = True

    def toggle_details() -> None:
        nonlocal details_visible
        if details_visible:
            details.pack_forget()
            details_btn.config(text="Details \u25b8")
            details_visible = False
        else:
            details.pack(fill="x", padx=18, pady=(0, 4))
            details_btn.config(text="Hide details \u25be")
            details_visible = True

    details_btn = tk.Button(bar, text="Details \u25b8", bd=0, bg=COL_ROW, fg=COL_ACCENT,
                            font=("Segoe UI", 9), command=toggle_details)
    details_btn.pack(side="right", padx=8)
    tk.Label(bar, text=f"{APP_NAME} v{APP_VERSION} - offline",
             bg=COL_ROW, fg="#9ca3af", font=("Segoe UI", 8)).pack(side="right")

    # ---------- actions ----------
    def do_install(p: dict) -> None:
        ac = sel_ac()
        if not ac:
            messagebox.showerror(APP_NAME,
                                  "No ArchiCAD installation is selected. Use Choose ArchiCAD folder "
                                  "and pick the folder that contains Archicad.exe.")
            return
        try:
            res = install_plugin(p["id"], ac, lambda m: None)
        except Exception as e:  # never let a button silently no-op
            messagebox.showerror(APP_NAME, f"Install failed: {e}")
            return
        if res.get("ok"):
            cur = installed_version(p, ac)
            status_var.set(f"{p['name']} {cur or ''} installed on {ac['label']}".strip())
            show_details(res.get("instructions", []))
        else:
            messagebox.showerror(APP_NAME, res.get("error", "install failed"))
            status_var.set(f"{p['name']}: install failed")
        refresh()

    def do_uninstall(p: dict) -> None:
        ac = sel_ac()
        if not ac:
            messagebox.showerror(APP_NAME,
                                  "No ArchiCAD installation is selected. Use Choose ArchiCAD folder "
                                  "and pick the folder that contains Archicad.exe.")
            return
        try:
            res = uninstall_plugin(p["id"], ac)
        except Exception as e:  # never let a button silently no-op
            messagebox.showerror(APP_NAME, f"Uninstall failed: {e}")
            return
        if res.get("ok"):
            status_var.set(f"{p['name']} uninstalled from {ac['label']}.")
            show_details([f"{p['name']} was removed from {ac['label']}."])
        else:
            messagebox.showerror(APP_NAME, res.get("error", "uninstall failed"))
        refresh()

    def do_save(p: dict) -> None:
        dest = filedialog.askdirectory(title=f"Choose the library folder for {p['name']}")
        if not dest:
            return
        try:
            res = save_object(p, Path(dest))
        except Exception as e:
            messagebox.showerror(APP_NAME, f"Save failed: {e}")
            return
        if res.get("ok"):
            status_var.set(f"Saved {p['name']} to {dest}")
            show_details(res.get("instructions", []))
        else:
            messagebox.showerror(APP_NAME, res.get("error", "save failed"))
            status_var.set(f"{p['name']}: save failed")

    def do_row(p: dict) -> None:
        if is_object(p):
            do_save(p)
            return
        ac = sel_ac()
        if not ac:
            messagebox.showerror(APP_NAME,
                                  "No ArchiCAD installation is selected. Use Choose ArchiCAD folder "
                                  "and pick the folder that contains Archicad.exe.")
            return
        st = plugin_status(p, ac)
        if st == "Unavailable":
            messagebox.showwarning(APP_NAME, unavailable_detail(p, ac))
            return
        if st == "Installed":
            do_uninstall(p)
        else:  # Not installed or Update
            do_install(p)

    def do_install_all() -> None:
        ac = sel_ac()
        if not ac:
            return
        n = 0
        errs = []
        for p in plugins:
            if is_object(p):
                continue
            if plugin_status(p, ac) in ("Not installed", "Update"):
                try:
                    if install_plugin(p["id"], ac, lambda m: None).get("ok"):
                        n += 1
                except Exception as e:
                    errs.append(f"{p['name']}: {e}")
        status_var.set(f"Installed/updated {n} plugin(s) on {ac['label']}."
                       + (f" {len(errs)} failed." if errs else ""))
        if errs:
            messagebox.showerror(APP_NAME, "Install failed for:\n" + "\n".join(errs))
        refresh()

    def do_uninstall_all() -> None:
        ac = sel_ac()
        if not ac:
            return
        n = 0
        errs = []
        for p in plugins:
            if is_object(p):
                continue
            if plugin_status(p, ac) == "Installed":
                try:
                    if uninstall_plugin(p["id"], ac, lambda m: None).get("ok"):
                        n += 1
                except Exception as e:
                    errs.append(f"{p['name']}: {e}")
        status_var.set(f"Uninstalled {n} plugin(s) from {ac['label']}."
                       + (f" {len(errs)} failed." if errs else ""))
        if errs:
            messagebox.showerror(APP_NAME, "Uninstall failed for:\n" + "\n".join(errs))
        refresh()

    def open_lib() -> None:
        ac = sel_ac()
        if not ac:
            return
        # Prefer the install location of an installed add-on plugin
        # (e.g. <AC>\Add-Ons\Local\GH Calculator); fall back to the
        # Add-Ons/Local root, then the GDL staging folder.
        d: Path | None = None
        for p in plugins:
            if p.get("kind") == "apx" and installed_version(p, ac):
                base = ac.get("writable_addons") or ac.get("addons_local") or ac.get("addons")
                if base:
                    cand = Path(base) / p["name"]
                    if cand.is_dir():
                        d = cand
                        break
        if d is None:
            base = ac.get("addons_local") or ac.get("addons")
            if base and Path(base).is_dir():
                d = Path(base)
        if d is None:
            d = lib_folder_for(ac)
            d.mkdir(parents=True, exist_ok=True)
        os.startfile(d)  # type: ignore[attr-defined]

    def do_export(plugin_id: str | None = None) -> None:
        dest = filedialog.askdirectory(title="Choose where to put the example JSON files")
        if not dest:
            return
        res = export_examples(Path(dest), plugin_id)
        if not res.get("ok"):
            messagebox.showerror(APP_NAME, res.get("error", "export failed"))
            return
        names = ", ".join(Path(p).name for p in res.get("written", []))
        status_var.set(f"Exported {names} to {dest}")
        if res.get("missing"):
            messagebox.showwarning(APP_NAME, "Some examples were missing:\n" + "\n".join(res["missing"]))

    for txt, cmd in (("Uninstall All", do_uninstall_all),
                     ("Install All", do_install_all),
                     ("Export examples", lambda: do_export(None)),
                     ("Open folder", open_lib)):
        tk.Button(act, text=txt, command=cmd, relief="solid", bd=1,
                  bg="#fdfdfe", padx=10).pack(side="right", padx=(6, 0))

    # ---------- rows ----------
    icon_refs: dict = {}

    def refresh(_event=None) -> None:
        nonlocal icon_refs
        ac = sel_ac()
        if ac:
            sub.config(text=f"Targeting {ac['full_version']}  -  {ac['folder']}   (fully offline)")
        else:
            sub.config(text="No ArchiCAD installation detected. Use Choose ArchiCAD folder "
                            "and pick the folder that contains Archicad.exe.")
        for w in inner.winfo_children():
            w.destroy()
        icon_refs = {}
        for p in plugins:
            st = plugin_status(p, ac) if ac else "Unavailable"
            row = tk.Frame(inner, bg=COL_ROW)
            row.pack(fill="x")

            img = make_icon(p.get("icon", "plus"), st in ("Installed", "Update"))
            if img:
                icon_refs[p["id"]] = img
                tk.Label(row, image=img, bg=COL_ROW).pack(side="left", padx=(14, 10), pady=10)
            else:
                tk.Label(row, text="\u25a0", bg=COL_ROW, fg=COL_SUB, width=4).pack(
                    side="left", padx=(14, 10), pady=10)

            txt = tk.Frame(row, bg=COL_ROW)
            txt.pack(side="left", fill="x", expand=True, pady=10)
            tk.Label(txt, text=f"{p['name']}  {p.get('version', '')}", bg=COL_ROW, fg=COL_TEXT,
                     font=("Segoe UI", 10, "bold")).pack(anchor="w")
            desc = p.get("description", "")
            if len(desc) > 100:
                desc = desc[:97] + "..."
            tk.Label(txt, text=desc, bg=COL_ROW, fg=COL_SUB, font=("Segoe UI", 9),
                     wraplength=480, justify="left").pack(anchor="w")
            info = tk.Label(txt, text="info", bg=COL_ROW, fg=COL_ACCENT,
                            font=("Segoe UI", 9, "overstrike"), cursor="hand2")
            info.pack(anchor="w", pady=(2, 0))

            def show_info(_e, pp=p):
                ac2 = sel_ac()
                lines = [f"{pp['name']} {pp.get('version', '')}   "
                         f"({pp['kind']}, min AC {pp.get('min_version', '?')})"]
                lines.append(pp.get("description", ""))
                lines.append("")
                if is_object(pp):
                    lines += [
                        "Press Save to and choose the library folder you want this object in.",
                        "In ArchiCAD open File > Libraries and Objects > Library Manager.",
                        "On the Libraries in Project tab, choose Add and pick that folder.",
                    ]
                elif ac2:
                    status = plugin_status(pp, ac2)
                    lines.append(f"Status for {ac2['label']}: {status}")
                    if status == "Unavailable":
                        lines.append(unavailable_detail(pp, ac2))
                    iv = installed_version(pp, ac2)
                    if iv:
                        lines.append(f"Installed version: {iv}")
                    lines.append("")
                    lines.append(f"Restart {ac2['label']} to load the add-on.")
                else:
                    lines.append(unavailable_detail(pp, None))
                show_details(lines)

            info.bind("<Button-1>", show_info)

            side = tk.Frame(row, bg=COL_ROW)
            side.pack(side="right", padx=14, pady=10)
            if is_object(p):
                btxt = "Save to"
            else:
                iv = installed_version(p, ac) if (ac and st in ("Installed", "Update")) else None
                if iv:
                    tk.Label(side, text=f"\u2713 installed {iv}", bg=COL_ROW, fg=COL_CHECK,
                             font=("Segoe UI", 9)).pack(side="left", padx=(0, 10))
                btxt = addon_button_text(st, p, ac)
            b = tk.Button(side, text=btxt, relief="solid", bd=1, bg="#fdfdfe",
                          padx=14, command=lambda pp=p: do_row(pp))
            b.pack(side="right")
            if p.get("examples"):
                tk.Button(side, text="Examples", relief="solid", bd=1, bg="#fdfdfe",
                          padx=8, command=lambda pp=p: do_export(pp["id"])).pack(side="right", padx=(0, 6))
            if is_object(p):
                package = p.get("files", {}).get("package", "")
                if not package or not (APP_ROOT / package).is_file():
                    b.config(state="disabled")
            elif st == "Unavailable":
                b.config(state="disabled")
            tk.Frame(inner, bg=COL_LINE, height=1).pack(fill="x", padx=14)

    def choose_archicad_folder() -> None:
        nonlocal acs
        initial = None
        current = sel_ac()
        if current:
            parent = Path(current["folder"]).parent
            if parent.is_dir():
                initial = str(parent)
        else:
            for root_path in AC_ROOTS:
                if root_path.is_dir():
                    initial = str(root_path)
                    break
                if root_path.parent.is_dir():
                    initial = str(root_path.parent)
                    break
        dialog = {"title": "Choose the ArchiCAD folder", "parent": root}
        if initial:
            dialog["initialdir"] = initial
        picked = filedialog.askdirectory(**dialog)
        if not picked:
            return
        installs, warning = recognise_archicad_folder(Path(picked))
        if warning or not installs:
            messagebox.showwarning(
                APP_NAME,
                warning or "Choose the ArchiCAD folder, the one that contains Archicad.exe.",
            )
            return
        versions = [ver for ver, _folder in installs]
        if len(versions) == 1:
            selected = versions[0]
        elif 28 in versions:
            selected = 28
        else:
            selected = max(versions)
        try:
            remember_archicad_folders([folder for _ver, folder in installs], selected)
        except OSError as exc:
            messagebox.showwarning(
                APP_NAME,
                "That ArchiCAD folder is selected for this session, but it could not be "
                f"saved for next time.\n\n{exc}",
            )
        acs = detect_archicads()
        by_version = {item["version"]: item for item in acs}
        for ver, folder in installs:
            current = by_version.get(ver)
            chosen = os.path.normcase(os.path.normpath(str(folder)))
            if current is None or os.path.normcase(os.path.normpath(current["folder"])) != chosen:
                by_version[ver] = _install_record(ver, folder)
        acs = sorted(by_version.values(), key=lambda item: item["version"])
        version_box["values"] = [item["version"] for item in acs]
        sel_ver.set(selected)
        if len(installs) == 1:
            ver, folder = installs[0]
            status_var.set(f"ArchiCAD {ver} is selected, from {folder}.")
        else:
            listed = ", ".join(f"ArchiCAD {ver}" for ver, _folder in installs)
            status_var.set(f"Added {listed}. ArchiCAD {selected} is selected.")
        refresh()

    choose_btn.config(command=choose_archicad_folder)
    version_box.bind("<<ComboboxSelected>>", refresh)
    refresh()
    status_var.set(f"Data folder: {DATA_ROOT}")
    root.mainloop()


def main() -> None:
    if len(sys.argv) > 1:
        sys.exit(cli(sys.argv[1:]))
    gui()


if __name__ == "__main__":
    main()
