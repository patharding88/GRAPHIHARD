#include "GHModManagerDialog.hpp"

#include <windows.h>
#include <string>
#include <cctype>
#include <wchar.h>
#include <algorithm>

namespace
{
constexpr wchar_t kLastFolderFile [] = L"\\GRAPHISOFT\\GH Mod Manager\\last-folder.txt";
const wchar_t* const kDotDot = L"..";

// ------------------------------------------------------------------ string helpers
// On Windows GS::UniChar::Layout is 16-bit and wchar_t is also 16-bit, so these
// are plain copies. All path logic runs on std::wstring; UniString is only used
// at the DGLib / API boundary.

std::wstring ToWide (const GS::UniString& s)
{
    std::wstring w;
    w.reserve (s.GetLength ());
    for (UIndex i = 0; i < s.GetLength (); ++i)
        w += (wchar_t) s[i];
    return w;
}

GS::UniString ToUni (const std::wstring& w)
{
    return GS::UniString (reinterpret_cast<const GS::UniChar::Layout*> (w.data ()), (USize) w.size ());
}

inline GS::UniString U (const wchar_t* s) { return ToUni (std::wstring (s)); }

GS::UniString IntToStr (int n)
{
    return ToUni (std::to_wstring (n));
}

// Fill the 256 char ASCII prompt buffer of API_GetPointType.
void CopyAscii (const wchar_t* s, char* dst, size_t cap)
{
    if (cap == 0 || s == nullptr)
        return;
    size_t i = 0;
    for (size_t k = 0; s[k] != 0 && i + 1 < cap; ++k) {
        wchar_t ch = s[k];
        if (ch >= 0x20 && ch < 0x7F)
            dst[i++] = (char) ch;
    }
    dst[i] = 0;
}

// Copy into API_LibPart unicode name buffers (GS::uchar_t).
void CopyUnicode (const std::wstring& s, GS::uchar_t* dst, size_t cap)
{
    size_t n = s.size ();
    if (n >= cap)
        n = cap - 1;
    for (size_t i = 0; i < n; ++i)
        dst[i] = (GS::uchar_t) (wchar_t) s[i];
    dst[n] = 0;
}

// ------------------------------------------------------------------ folder scanning

// Fill dirs/mods arrays with the folder contents (dirs sorted, mods = names
// without the .mod extension, sorted). Returns false when the folder cannot
// be read.
bool FindFolderEntries (const std::wstring& folder, std::vector<std::wstring>& dirs, std::vector<std::wstring>& mods)
{
    dirs.clear ();
    mods.clear ();

    std::wstring pattern = folder;
    if (pattern.empty () || pattern.back () != L'\\')
        pattern += L'\\';
    pattern += L'*';

    WIN32_FIND_DATAW fd {};
    HANDLE h = ::FindFirstFileW (pattern.c_str (), &fd);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    do {
        std::wstring name (fd.cFileName);
        if (name == L"." || name == L"..")
            continue;
        bool isDir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (isDir) {
            dirs.push_back (name);
        } else if (name.size () > 4) {
            std::wstring ext = name.substr (name.size () - 4);
            std::transform (ext.begin (), ext.end (), ext.begin (),
                            [] (wchar_t c) { return (wchar_t) ::tolower ((unsigned char) c); });
            if (ext == L".mod")
                mods.push_back (name.substr (0, name.size () - 4));
        }
    } while (::FindNextFileW (h, &fd));
    ::FindClose (h);

    std::sort (dirs.begin (), dirs.end (), [] (const std::wstring& a, const std::wstring& b) {
        return _wcsicmp (a.c_str (), b.c_str ()) < 0;
    });
    std::sort (mods.begin (), mods.end (), [] (const std::wstring& a, const std::wstring& b) {
        return _wcsicmp (a.c_str (), b.c_str ()) < 0;
    });
    return true;
}

// ------------------------------------------------------- path helpers (wstring)

std::wstring NormalizeFolder (const std::wstring& path)
{
    std::wstring p = path;
    // Strip trailing separators (but keep a drive root like C:\ intact).
    while (p.size () > 3 && (p.back () == L'\\' || p.back () == L'/'))
        p.pop_back ();
    // Absolute paths only (drive like C:\... or UNC \\server\share).
    if (p.size () < 3 || p[1] != L':')
        return std::wstring ();
    return p;
}

bool IsRootFolder (const std::wstring& folder)
{
    if (folder.size () == 3 && folder[1] == L':')
        return true; // drive root (C:)
    if (folder.size () >= 2 && folder[0] == L'\\' && folder[1] == L'\\') {
        int backslashes = 0;
        for (wchar_t c : folder)
            if (c == L'\\')
                ++backslashes;
        return backslashes == 2; // UNC root
    }
    return false;
}

std::wstring ParentFolder (const std::wstring& folder)
{
    if (IsRootFolder (folder))
        return std::wstring ();
    size_t pos = 0;
    for (size_t i = 0; i < folder.size (); ++i)
        if (folder[i] == L'\\')
            pos = i;
    std::wstring parent = folder.substr (0, pos);
    if (parent.size () == 2 && parent[1] == L':')
        parent += L'\\'; // "C" -> "C:\"
    return parent;
}
}

GS::Ref<GHModManagerDialog> GHModManagerDialog::instance;

const GS::Guid& GHModManagerDialog::PaletteGuid ()
{
    // Distinct fixed GUID - docking identity is per palette
    // (GH Audio Manager uses 7B3E6C14-...).
    static GS::Guid guid ("C4A9E5D2-3F7B-4C8A-B1E6-9D0F2A7C5E48");
    return guid;
}

Int32 GHModManagerDialog::PaletteRefId ()
{
    static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
    return refId;
}

GSErrCode GHModManagerDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
    if (referenceID == PaletteRefId ()) {
        switch (messageID) {
            case APIPalMsg_OpenPalette:
                if (!HasInstance ())
                    CreateInstance ();
                GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_ClosePalette:
            case APIPalMsg_HidePalette_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().HidePalette ();
                break;
            case APIPalMsg_HidePalette_End:
                if (HasInstance () && !GetInstance ().IsVisible ())
                    GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_DisableItems_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().DisableItems ();
                break;
            case APIPalMsg_DisableItems_End:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().EnableItems ();
                break;
            case APIPalMsg_IsPaletteVisible:
                *(reinterpret_cast<bool*> (param)) = HasInstance () && GetInstance ().IsVisible ();
                break;
            default:
                break;
        }
    }
    return NoError;
}

GHModManagerDialog::GHModManagerDialog () :
    DG::Palette (ACAPI_GetOwnResModule (), GHModManagerPaletteResId, ACAPI_GetOwnResModule (), PaletteGuid ()),
    folderLabel (GetReference (), FolderLabelId),
    dirsLabel (GetReference (), DirsLabelId),
    modsLabel (GetReference (), ModsLabelId),
    statusText (GetReference (), StatusId),
    folderEdit (GetReference (), FolderEditId),
    btnBrowse (GetReference (), BtnBrowseId),
    btnAdd (GetReference (), BtnAddId),
    btnRefresh (GetReference (), BtnRefreshId),
    dirsList (GetReference (), DirsListId),
    modsList (GetReference (), ModsListId),
    m_currentFolder (L""),
    m_dirs (),
    m_mods (),
    m_rebuilding (false)
{
    Attach (*this);
    AttachToAllItems (*this);
    BeginEventProcessing ();

    // Single full-width text column per list. Tab fields must be
    // defined explicitly - they are 1-based and text is written to
    // tab 1 (writing tab 0 silently lands nowhere).
    SetupListTabFields ();

    // Navigating the folder tree: a subfolder selection changes the path.
    dirsList.onSelectionChanged += [this] (const DG::ListBox&, const DG::ItemSelectionChangeEventArg&) {
        OnDirsSelectionChanged ();
    };

    // Double-clicking a .mod places it - favourites palette behaviour.
    modsList.onMouseDoubleClick += [this] (const DG::ListBox&, const DG::ListBoxItemMouseEventArg& ev) {
        if (ev.pressedItem != 0)
            AddToPlan ();
    };

    OpenInitialFolder ();
}

GHModManagerDialog::~GHModManagerDialog ()
{
    EndEventProcessing ();
}

void GHModManagerDialog::ShowPalette ()
{
    Show ();
}

void GHModManagerDialog::HidePalette ()
{
    Hide ();
}

bool GHModManagerDialog::HasInstance ()
{
    return instance != nullptr;
}

void GHModManagerDialog::CreateInstance ()
{
    if (!HasInstance ()) {
        instance = new GHModManagerDialog ();
        ACAPI_KeepInMemory (true);
    }
}

GHModManagerDialog& GHModManagerDialog::GetInstance ()
{
    DBASSERT (HasInstance ());
    return *instance;
}

void GHModManagerDialog::DestroyInstance ()
{
    instance = nullptr;
}

void GHModManagerDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    // Keep the palette alive (folder state stays) - just hide it.
    Hide ();
    *accepted = true;
}

void GHModManagerDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
    ReloadLists ();
}

void GHModManagerDialog::OpenInitialFolder ()
{
    std::wstring last = ToWide (LastFolderPath ());
    if (NormalizeFolder (last).empty ()) {
        // No remembered folder: start at the user's Desktop.
        wchar_t desktop [MAX_PATH] {};
        ::SHGetFolderPathW (nullptr, CSIDL_DESKTOP, nullptr, 0, desktop);
        last = desktop;
    }
    NavigateTo (ToUni (last));
}

void GHModManagerDialog::SetStatus (const GS::UniString& text)
{
    statusText.SetText (text);
    statusText.Invalidate ();
}

bool GHModManagerDialog::BrowseFolderDialog ()
{
    BROWSEINFOW bi {};
    bi.hwndOwner = ::GetForegroundWindow ();
    bi.lpszTitle = L"Choose the folder that contains your .mod files";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_EDITBOX;

    LPITEMIDLIST pidl = SHBrowseForFolderW (&bi);
    if (pidl == nullptr)
        return false;

    wchar_t pathBuf [4096] {};
    bool ok = SHGetPathFromIDListW (pidl, pathBuf);
    CoTaskMemFree (pidl);
    if (!ok)
        return false;

    NavigateTo (ToUni (std::wstring (pathBuf)));
    return true;
}

void GHModManagerDialog::NavigateTo (const GS::UniString& folder)
{
    std::wstring norm = NormalizeFolder (ToWide (folder));
    if (norm.empty ()) {
        SetStatus (U (L"Type a valid absolute folder path, e.g. C:\\Mods, or use the ... button."));
        return;
    }
    m_currentFolder = norm;
    m_dirs.clear ();
    m_mods.clear ();
    folderEdit.SetText (ToUni (norm));
    folderEdit.Invalidate ();
    ReloadLists ();
    SaveLastFolder (norm);
}

void GHModManagerDialog::ReloadLists ()
{
    m_rebuilding = true;

    std::vector<std::wstring> dirs, mods;
    bool ok = FindFolderEntries (m_currentFolder, dirs, mods);

    if (ok) {
        if (!IsRootFolder (m_currentFolder))
            m_dirs.push_back (kDotDot);
        m_dirs.insert (m_dirs.end (), dirs.begin (), dirs.end ());
        m_mods = std::move (mods);
    } else {
        m_dirs.clear ();
        m_mods.clear ();
    }

    // Rebuild the subfolder list.
    while (dirsList.GetItemCount () > 0)
        dirsList.DeleteItem ((short) dirsList.GetItemCount ());
    for (const auto& d : m_dirs) {
        dirsList.AppendItem ();
        dirsList.SetTabItemText ((short) dirsList.GetItemCount (), 1, ToUni (d));
    }

    // Rebuild the .mod list.
    while (modsList.GetItemCount () > 0)
        modsList.DeleteItem ((short) modsList.GetItemCount ());
    for (const auto& m : m_mods) {
        modsList.AppendItem ();
        modsList.SetTabItemText ((short) modsList.GetItemCount (), 1, ToUni (m));
    }

    m_rebuilding = false;

    if (ok) {
        int dirCount = (int) m_dirs.size () - (IsRootFolder (m_currentFolder) ? 0 : 1);
        SetStatus (IntToStr (dirCount) + U (L" subfolder(s), ") + IntToStr ((int) m_mods.size ()) + U (L" .mod file(s)"));
    } else {
        SetStatus (U (L"Could not read this folder."));
    }
}

void GHModManagerDialog::SetupListTabFields ()
{
    // One full-width column per list box. Tab fields are 1-based:
    // the first field is index 1, and SetTabItemText (item, 0, ...)
    // writes to a non-existent field, so items render with no text.
    // Mirrors the DevKit AddOnObject_Manager pattern.
    DG::SingleSelListBox* lists[2] = { &dirsList, &modsList };
    for (DG::SingleSelListBox* list : lists) {
        DG::Rect r = list->GetRect ();
        short w = (short)(r.GetRight () - r.GetLeft ());
        if (w <= 0)
            w = 316; // GDLG design width, if the rect is not live yet
        w = (short)(w - 18); // leave room for the vertical scrollbar
        if (w < 60)
            w = 60;
        list->SetTabFieldCount (1);
        list->SetTabFieldProperties (1, 0, w, DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
    }
}

void GHModManagerDialog::PanelResized (const DG::PanelResizeEvent&)
{
    // Keep the single column spanning the (re)sized list box.
    SetupListTabFields ();
}

void GHModManagerDialog::OnDirsSelectionChanged ()
{
    if (m_rebuilding)
        return;
    short sel = dirsList.GetSelectedItem ();
    if (sel <= 0 || (UIndex) sel > m_dirs.size ())
        return;
    const std::wstring& dir = m_dirs[sel - 1];
    std::wstring target = (dir == kDotDot)
        ? ParentFolder (m_currentFolder)
        : m_currentFolder + L"\\" + dir;
    if (!target.empty ())
        NavigateTo (ToUni (target));
}

// Register the .mod file as a hotlink node and return its Guid. A .mod is an
// ArchiCAD hotlink/module file (a simplified .pln container), not a GDL
// object, so it is inserted through the Hotlink API - the same operation
// ArchiCAD performs when the file is dragged into the plan.
bool GHModManagerDialog::CreateHotlinkNodeForMod (const std::wstring& modPath, const std::wstring& displayName, API_Guid& outGuid)
{
    API_HotlinkNode node {};
    node.type = APIHotlink_Module;
    node.storyRangeType = APIHotlink_AllStories;
    node.refFloorInd = 0;
    node.ownerId = 0;
    node.sourceType = APIHotlink_LocalFile;
    node.sourceLocation = new IO::Location (ToUni (modPath));
    CopyUnicode (displayName, node.name, sizeof (node.name));

    GSErrCode err = ACAPI_Hotlink_CreateHotlinkNode (&node);
    if (err != NoError)
        return false;
    outGuid = node.guid;
    return true;
}

void GHModManagerDialog::AddToPlan ()
{
    short sel = modsList.GetSelectedItem ();
    if (sel <= 0 || (UIndex) sel > m_mods.size ()) {
        SetStatus (U (L"Select a .mod file first (or double-click it)."));
        return;
    }
    const std::wstring modName = m_mods[sel - 1];
    const std::wstring modPath = m_currentFolder + L"\\" + modName + L".mod";

    // Verify the file still exists (it may have been removed since the list was shown).
    if (::GetFileAttributesW (modPath.c_str ()) == INVALID_FILE_ATTRIBUTES) {
        std::wstring msg = L"'";
        msg += modName;
        msg += L"' no longer exists in this folder. Press Refresh.";
        SetStatus (ToUni (msg));
        return;
    }

    std::wstring placing = L"Click the plan to place '";
    placing += modName;
    placing += L"' ...";
    SetStatus (ToUni (placing));

    API_GetPointType pointInfo {};
    CopyAscii (L"Click the plan to place the mod", pointInfo.prompt, sizeof (pointInfo.prompt));
    pointInfo.changeFilter = false;
    pointInfo.changePlane = false;
    GSErrCode err = ACAPI_UserInput_GetPoint (&pointInfo);
    if (err == APIERR_CANCEL) {
        SetStatus (U (L"Placement cancelled."));
        return;
    }
    if (err != NoError) {
        std::wstring msg = L"Could not get the cursor point (error ";
        msg += std::to_wstring ((int) err);
        msg += L").";
        SetStatus (ToUni (msg));
        return;
    }

    // Build the hotlink element up-front (head + type + placement). The node
    // and the element are both created inside one undoable command so that
    // Undo removes both (node creation is non-undoable on its own).
    API_Element element {};
    element.header.type = API_HotlinkID;
    element.header.layer = APIApplicationLayerAttributeIndex;
    element.hotlink.type = APIHotlink_Module;
    // Pure translation to the cursor point (2D plan placement).
    API_Tranmat& tm = element.hotlink.transformation;
    tm.tmx[0]  = 1.0;  tm.tmx[1]  = 0.0;  tm.tmx[2]  = 0.0;  tm.tmx[3]  = pointInfo.pos.x;
    tm.tmx[4]  = 0.0;  tm.tmx[5]  = 1.0;  tm.tmx[6]  = 0.0;  tm.tmx[7]  = pointInfo.pos.y;
    tm.tmx[8]  = 0.0;  tm.tmx[9]  = 0.0;  tm.tmx[10] = 1.0;  tm.tmx[11] = pointInfo.pos.z;

    GSErrCode cerr = ACAPI_CallUndoableCommand (U (L"GH Mod Manager - Place mod as hotlink module"), [&] () -> GSErrCode {
        API_Guid nodeGuid = APINULLGuid;
        if (!CreateHotlinkNodeForMod (modPath, modName, nodeGuid))
            return APIERR_GENERAL;
        element.hotlink.hotlinkNodeGuid = nodeGuid;
        return ACAPI_Element_Create (&element, nullptr);
    });

    if (cerr == NoError) {
        std::wstring msg = L"Placed '";
        msg += modName;
        msg += L"' as a hotlink module.";
        SetStatus (ToUni (msg));
    } else {
        std::wstring msg = L"Could not place '";
        msg += modName;
        msg += L"' as a hotlink module (error ";
        msg += std::to_wstring ((int) cerr);
        msg += L").";
        SetStatus (ToUni (msg));
    }
}

GS::UniString GHModManagerDialog::LastFolderPath (void) const
{
    wchar_t appData [MAX_PATH] {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return GS::UniString ();
    std::wstring file = appData;
    file += kLastFolderFile;

    HANDLE h = ::CreateFileW (file.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return GS::UniString ();

    wchar_t buf [4096] {};
    DWORD n = 0;
    ::ReadFile (h, buf, sizeof (buf) - 2, &n, nullptr);
    ::CloseHandle (h);
    if (n < 2)
        return GS::UniString (L"");
    buf[n] = 0;
    std::wstring w (buf);
    while (!w.empty () && (w.back () == L'\n' || w.back () == L'\r'))
        w.pop_back ();
    return ToUni (w);
}

void GHModManagerDialog::SaveLastFolder (const std::wstring& folder) const
{
    wchar_t appData [MAX_PATH] {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return;
    std::wstring dir = appData;
    dir += L"\\GRAPHISOFT\\GH Mod Manager";
    ::CreateDirectoryW (dir.c_str (), nullptr);
    std::wstring file = dir + L"\\last-folder.txt";
    HANDLE h = ::CreateFileW (file.c_str (), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::wstring w = folder;
    w += L"\r\n";
    DWORD written = 0;
    ::WriteFile (h, w.data (), (DWORD) (w.size () * sizeof (wchar_t)), &written, nullptr);
    ::CloseHandle (h);
}

void GHModManagerDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    // Canonical DGLib pattern: identify the button by pointer, not by id.
    const DG::ButtonItem* src = ev.GetSource ();

    if (src == &btnBrowse) {
        BrowseFolderDialog ();
    } else if (src == &btnRefresh) {
        // Also pick up a path typed into the edit field.
        std::wstring norm = NormalizeFolder (ToWide (folderEdit.GetText ()));
        if (!norm.empty ())
            NavigateTo (ToUni (norm));
        else
            ReloadLists ();
    } else if (src == &btnAdd) {
        AddToPlan ();
    }
}
