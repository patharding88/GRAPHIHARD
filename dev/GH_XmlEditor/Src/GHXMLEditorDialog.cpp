#include "GHXMLEditorDialog.hpp"
#include "ResourceIds.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>

#include <cctype>
#include <cstring>
#include <algorithm>
#include <string>

namespace
{
    std::wstring ToWide (const GS::UniString& s)
    {
        return GS::ToWString (s);
    }

    GS::UniString ToUni (const std::wstring& w)
    {
        return GS::ToUniString (w);
    }

    inline GS::UniString U (const wchar_t* s)
    {
        return ToUni (std::wstring (s));
    }

    // ASCII (Latin-1 range) view of a GS::UniString - for dbKey/uiKey matching.
    std::string ToAscii (const GS::UniString& s)
    {
        const std::wstring w = GS::ToWString (s);
        std::string out;
        for (const wchar_t c : w)
        {
            if (c >= 0x20 && c < 0x7F)
                out += static_cast<char> (c);
        }
        return out;
    }

    std::wstring TrimW (std::wstring s)
    {
        while (!s.empty () && (s.front () == L' ' || s.front () == L'\t' || s.front () == L'\r' || s.front () == L'\n'))
            s.erase (0, 1);
        while (!s.empty () && (s.back () == L' ' || s.back () == L'\t' || s.back () == L'\r' || s.back () == L'\n'))
            s.pop_back ();
        return s;
    }

    std::string LowerAscii (std::string s)
    {
        for (auto& c : s)
            c = static_cast<char> (::tolower (static_cast<unsigned char> (c)));
        return s;
    }

    // Standard GUID shape: 8-4-4-4-12 hex with dashes
    bool IsGuidLike (const std::string& s)
    {
        if (s.size () != 36)
            return false;
        for (size_t i = 0; i < s.size (); ++i)
        {
            const bool dashPos = (i == 8 || i == 13 || i == 18 || i == 23);
            const bool ok = dashPos
                ? (s[i] == '-')
                : (::isxdigit (static_cast<unsigned char> (s[i])) != 0);
            if (!ok)
                return false;
        }
        return true;
    }

    // Custom dbKey "autotext-<CATEGORY>-<GUID>" -> category (e.g. "SITE"), or "" if absent
    std::string CustomCategory (const std::string& dbKey)
    {
        static const std::string kPrefix = "autotext-";
        if (dbKey.size () <= kPrefix.size ())
            return std::string ();
        const std::string rest = dbKey.substr (kPrefix.size ());
        const size_t dash = rest.find ('-');
        if (dash == std::string::npos)
            return std::string ();
        if (IsGuidLike (rest.substr (dash + 1)))
            return rest.substr (0, dash);
        return std::string ();
    }

    // Custom dbKey -> GUID portion (used when importing fields)
    std::string CustomGuid (const std::string& dbKey)
    {
        static const std::string kPrefix = "autotext-";
        if (dbKey.size () <= kPrefix.size ())
            return std::string ();
        const std::string rest = dbKey.substr (kPrefix.size ());
        const size_t dash = rest.find ('-');
        if (dash == std::string::npos)
            return rest;
        if (IsGuidLike (rest.substr (dash + 1)))
            return rest.substr (dash + 1);
        return rest;
    }
}

GS::Ref<GHXMLEditorDialog> GHXMLEditorDialog::instance;

const GS::Guid& GHXMLEditorDialog::PaletteGuid (void)
{
    static GS::Guid guid ("E5B7C2A1-6D4F-4A9C-8B3E-2F1D0C9A7E64");
    return guid;
}

Int32 GHXMLEditorDialog::PaletteRefId (void)
{
    static Int32 refId (GS::CalculateHashValue (PaletteGuid ()));
    return refId;
}

// ArchiCAD does not send OpenPalette on a cold start, and quitting hides the
// palette before it asks. The file is written as soon as the palette is shown
// and cleared only when the user closes it while it is still on screen.
static bool paletteLeftOpen = false;
static bool appQuitting = false;

static std::wstring OpenStatePath ()
{
    wchar_t appData[MAX_PATH] = {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return std::wstring ();
    const std::wstring dir = std::wstring (appData) + L"\\GraphiHard";
    ::CreateDirectoryW (dir.c_str (), nullptr);
    return dir + L"\\GHXmlEditor.open";
}

static void SaveOpenState (bool open)
{
    const std::wstring path = OpenStatePath ();
    if (path.empty ())
        return;
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    const char mark = open ? '1' : '0';
    DWORD wrote = 0;
    ::WriteFile (file, &mark, 1, &wrote, nullptr);
    ::CloseHandle (file);
}

static bool LoadOpenState ()
{
    const std::wstring path = OpenStatePath ();
    if (path.empty ())
        return false;
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    char mark = 0;
    DWORD got = 0;
    ::ReadFile (file, &mark, 1, &got, nullptr);
    ::CloseHandle (file);
    return got == 1 && mark == '1';
}

// ArchiCAD asks IsPaletteVisible while the palette is being registered.
// The saved open state has to be loaded before that, or OpenPalette is
// never sent and the dock stays empty.
static bool intentLoaded = false;
static bool hiddenTemporarily = false;

static void TraceStartup (const char* msg)
{
    wchar_t appData[MAX_PATH] = {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return;
    const std::wstring path = std::wstring (appData) + L"\\GraphiHard\\palette-startup.log";
    HANDLE file = ::CreateFileW (path.c_str (), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
        OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    SYSTEMTIME st;
    ::GetLocalTime (&st);
    char line[240];
    const int n = ::wsprintfA (line, "%02u:%02u:%02u GHXmlEditor %s\r\n",
        st.wHour, st.wMinute, st.wSecond, msg);
    DWORD wrote = 0;
    ::WriteFile (file, line, static_cast<DWORD> (n), &wrote, nullptr);
    ::CloseHandle (file);
}

static void LoadIntent ()
{
    if (intentLoaded)
        return;
    intentLoaded = true;
    paletteLeftOpen = LoadOpenState ();
    TraceStartup (paletteLeftOpen ? "intent-yes" : "intent-no");
}

GSErrCode GHXMLEditorDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
    if (referenceID == PaletteRefId ())
    {
        switch (messageID)
        {
            case APIPalMsg_OpenPalette:
                TraceStartup ("open-palette");
                if (!HasInstance ())
                    CreateInstance ();
                GetInstance ().ShowPalette ();
                break;
            case APIPalMsg_ClosePalette:
                TraceStartup ("close-palette");
                hiddenTemporarily = false;
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().HidePalette ();
                break;
            case APIPalMsg_HidePalette_Begin:
                if (HasInstance () && GetInstance ().IsVisible ()) {
                    hiddenTemporarily = true;
                    GetInstance ().HidePalette ();
                } else {
                    hiddenTemporarily = false;
                }
                break;
            case APIPalMsg_HidePalette_End:
                if (!appQuitting && hiddenTemporarily && HasInstance () && !GetInstance ().IsVisible ())
                    GetInstance ().ShowPalette ();
                hiddenTemporarily = false;
                break;
            case APIPalMsg_IsPaletteVisible: {
                const bool visible = HasInstance () && GetInstance ().IsVisible ();
                TraceStartup (visible ? "query-yes" : "query-no");
                *(reinterpret_cast<bool*> (param)) = visible;
                break;
            }
            default:
                break;
        }
    }
    return NoError;
}

bool GHXMLEditorDialog::HasInstance (void)
{
    return instance != nullptr;
}

void GHXMLEditorDialog::CreateInstance (void)
{
    if (!HasInstance ())
        instance = new GHXMLEditorDialog;
}

GHXMLEditorDialog& GHXMLEditorDialog::GetInstance (void)
{
    if (!HasInstance ())
        CreateInstance ();
    return *instance;
}

void GHXMLEditorDialog::DestroyInstance (void)
{
    if (instance != nullptr)
        instance = nullptr;
}

GHXMLEditorDialog::GHXMLEditorDialog ():
    DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
    statusText (GetReference (), GhXmlRes::StatusId),
    btnSave (GetReference (), GhXmlRes::SaveId),
    btnExport (GetReference (), GhXmlRes::ExportId),
    btnImport (GetReference (), GhXmlRes::ImportId),
    btnAddField (GetReference (), GhXmlRes::AddFieldId),
    btnRemove (GetReference (), GhXmlRes::RemoveId),
    fieldsList (GetReference (), GhXmlRes::FieldsId)
{
    Attach (*this);
    AttachToAllItems (*this);
    BeginEventProcessing ();
    EnableIdleEvent (true);

    SetupListTabFields ();

    // Single click: collapse/expand a category, open a link in the browser,
    // or open the edit dialog for a value field.
    fieldsList.onMouseClick += [this] (const DG::ListBox&, const DG::ListBoxItemMouseEventArg& ev) {
        const int ri = static_cast<int> (ev.pressedItem) - 1;
        if (ri < 0 || ri >= static_cast<int> (rows_.size ()))
            return;
        const Row& row = rows_[ri];
        if (row.isHeader) {
            ToggleCollapse (row);
        } else if (row.entryIdx >= 0 && row.entryIdx < static_cast<int> (entries_.size ())) {
            const GS::UniString& val = entries_[row.entryIdx].value;
            if (IsLink (val))
                OpenLink (val);
            else
                DoEditEntry (row.entryIdx);
        }
    };

    // Double click: edit the field value (also the way to edit link fields).
    fieldsList.onMouseDoubleClick += [this] (const DG::ListBox&, const DG::ListBoxItemMouseEventArg& ev) {
        const int ri = static_cast<int> (ev.pressedItem) - 1;
        if (ri < 0 || ri >= static_cast<int> (rows_.size ()))
            return;
        const Row& row = rows_[ri];
        if (!row.isHeader && row.entryIdx >= 0 && row.entryIdx < static_cast<int> (entries_.size ()))
            DoEditEntry (row.entryIdx);
    };

    ReloadFromProject ();
    UpdateStatus ();
}

GHXMLEditorDialog::~GHXMLEditorDialog ()
{
    EndEventProcessing ();
}

void GHXMLEditorDialog::NoteAppQuit (void)
{
    appQuitting = true;
    TraceStartup ("quit");
    LoadIntent ();
    if (paletteLeftOpen)
        SaveOpenState (true);
}

void GHXMLEditorDialog::RestoreIfLeftOpen (void)
{
    LoadIntent ();
}

static void SetMenuChecked (bool checked)
{
#ifdef ServerMainVers_2700
    API_MenuItemRef itemRef = {};
    itemRef.menuResID = ID_ADDON_MENU;
    itemRef.itemIndex = 1;
    GSFlags flags = 0;
    if (ACAPI_MenuItem_GetMenuItemFlags (&itemRef, &flags) != NoError)
        return;
    if (checked)
        flags |= API_MenuItemChecked;
    else
        flags &= ~API_MenuItemChecked;
    ACAPI_MenuItem_SetMenuItemFlags (&itemRef, &flags);
#else
    (void) checked;
#endif
}

void GHXMLEditorDialog::ShowPalette (void)
{
    paletteLeftOpen = true;
    intentLoaded = true;
    SaveOpenState (true);
    TraceStartup ("Show()");
    Show ();
    SetMenuChecked (true);
}

void GHXMLEditorDialog::HidePalette (void)
{
    if (IsVisible ())
        Hide ();
    SetMenuChecked (false);
}

bool GHXMLEditorDialog::IsShownOnScreen (void) const
{
    HWND hwnd = reinterpret_cast<HWND> (GetWindow ());
    return hwnd != nullptr && ::IsWindowVisible (hwnd) != FALSE;
}

void GHXMLEditorDialog::CloseByUser (void)
{
    // Quit hides the palette before the close box fires, and a palette can
    // also sit "open" in DG while the dock is not drawing it. Neither of
    // those is the user closing it, so only a window that is really on
    // screen is allowed to clear the saved state.
    if (!appQuitting && IsShownOnScreen ()) {
        paletteLeftOpen = false;
        intentLoaded = true;
        SaveOpenState (false);
        TraceStartup ("user-close");
    }
    HidePalette ();
}

void GHXMLEditorDialog::ToggleFromMenu (void)
{
    if (!HasInstance ())
        CreateInstance ();
    if (GetInstance ().IsShownOnScreen ())
        GetInstance ().CloseByUser ();
    else
        GetInstance ().ShowPalette ();
}

void GHXMLEditorDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
    ReloadFromProject ();
    UpdateStatus ();
}

void GHXMLEditorDialog::PanelResized (const DG::PanelResizeEvent&)
{
    SetupListTabFields ();
}

void GHXMLEditorDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    CloseByUser ();
    *accepted = true;
}

// Auto-save: whenever the app is idle and there are pending edits, push them to the project.
void GHXMLEditorDialog::PanelIdle (const DG::PanelIdleEvent&)
{
    if (hasDirty_ && !m_modalOpen)
        DoSave ();
}

void GHXMLEditorDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    const DG::ButtonItem* src = ev.GetSource ();
    if (src == &btnSave)
        DoSave ();
    else if (src == &btnExport)
        DoExport ();
    else if (src == &btnImport)
        DoImport ();
    else if (src == &btnAddField)
        DoAddField ();
    else if (src == &btnRemove)
        DoRemoveField ();
}

void GHXMLEditorDialog::SetupListTabFields (void)
{
    const int w = GetClientWidth () > 0 ? (GetClientWidth () - 24) : 316;
    fieldsList.SetTabFieldCount (1);
    fieldsList.SetTabFieldProperties (1, 0, static_cast<short> (w), DG::ListBox::Left, DG::ListBox::EndTruncate, false, true);
}

// Re-read every field straight from the project (fresh copy: nothing is dirty).
void GHXMLEditorDialog::ReloadFromProject (void)
{
    entries_.clear ();
    collapsed_.clear (); // every reload starts with all categories closed

    GS::Array<GS::ArrayFB<GS::UniString, 3>> triplets;
    if (ACAPI_AutoText_GetAutoTexts (&triplets, APIAutoText_Fixed) == NoError)
    {
        for (const auto& t : triplets)
        {
            Entry e;
            e.uiKey = t[0];
            e.dbKey = t[1];
            e.value = t[2];
            e.isCustom = false;
            entries_.push_back (e);
        }
    }

    GS::Array<GS::ArrayFB<GS::UniString, 3>> customs;
    if (ACAPI_AutoText_GetAutoTexts (&customs, APIAutoText_Custom) == NoError)
    {
        for (const auto& t : customs)
        {
            Entry e;
            e.uiKey = t[0];
            e.dbKey = t[1];
            e.value = t[2];
            e.isCustom = true;
            entries_.push_back (e);
        }
    }

    hasDirty_ = false;
    RebuildRows ();
    RefreshList ();
}

GS::UniString GHXMLEditorDialog::CategoryOf (const Entry& e) const
{
    if (!e.isCustom)
    {
        const std::string db = ToAscii (e.dbKey);
        if (db.rfind ("PROJECT", 0) == 0)
            return U (L"Project");
        if (db == "KEYWORDS" || db == "NOTES")
            return U (L"Project");
        if (db.rfind ("SITE", 0) == 0)
            return U (L"Site");
        if (db.rfind ("BUILDING", 0) == 0)
            return U (L"Building");
        if (db.rfind ("CONTACT", 0) == 0)
            return U (L"Contacts");
        if (db.rfind ("CLIENT", 0) == 0)
            return U (L"Client");
        return U (L"Other");
    }

    const std::string cat = CustomCategory (ToAscii (e.dbKey));
    if (cat.empty ())
        return U (L"Custom");
    return ToUni (std::wstring (cat.begin (), cat.end ()));
}

bool GHXMLEditorDialog::IsLink (const GS::UniString& v)
{
    const std::string a = LowerAscii (ToAscii (v));
    return a.rfind ("http://", 0) == 0
        || a.rfind ("https://", 0) == 0
        || a.rfind ("mailto:", 0) == 0;
}

void GHXMLEditorDialog::OpenLink (const GS::UniString& v)
{
    const std::wstring url = ToWide (v);
    if (url.find (L":") == std::wstring::npos)
        return;
    ::ShellExecuteW (nullptr, L"open", url.c_str (), nullptr, nullptr, SW_SHOWNORMAL);
}

void GHXMLEditorDialog::RebuildRows (void)
{
    rows_.clear ();

    // Custom categories in order of first appearance
    std::vector<std::wstring> customCats;
    for (const auto& e : entries_)
    {
        if (!e.isCustom)
            continue;
        const std::wstring c = ToWide (CategoryOf (e));
        if (std::find (customCats.begin (), customCats.end (), c) == customCats.end ())
            customCats.push_back (c);
    }

    auto emit = [this] (const std::wstring& cat, const std::vector<int>& idxs) {
        // Default state: collapsed. Only categories the user explicitly opened stay open.
        const bool collapsed = collapsed_.count (cat) ? collapsed_.at (cat) : true;
        Row header;
        header.isHeader = true;
        header.category = ToUni (cat);
        header.text = U (collapsed ? L"\u25B6 " : L"\u25BC ") + ToUni (cat) + U (L"  (")
            + ToUni (std::to_wstring (idxs.size ())) + U (L")");
        rows_.push_back (header);
        if (!collapsed)
        {
            for (const int i : idxs)
            {
                const Entry& e = entries_[i];
                Row r;
                r.entryIdx = i;
                std::wstring t = ToWide (e.uiKey);
                std::wstring v = ToWide (e.value);
                if (v.size () > 60)
                    v = v.substr (0, 60) + L"\u2026";
                t += L"\t" + v;
                if (e.dirty)
                    t = L"* " + t;
                r.text = ToUni (t);
                rows_.push_back (r);
            }
        }
    };

    // Standard categories first, in a stable order
    static const wchar_t* kFixedOrder [] = { L"Project", L"Site", L"Building", L"Contacts", L"Client", L"Other" };
    for (const wchar_t* cat : kFixedOrder)
    {
        std::vector<int> idxs;
        for (int i = 0; i < static_cast<int> (entries_.size ()); ++i)
        {
            if (!entries_[i].isCustom && ToWide (CategoryOf (entries_[i])) == cat)
                idxs.push_back (i);
        }
        if (!idxs.empty ())
            emit (std::wstring (cat), idxs);
    }

    for (const auto& cat : customCats)
    {
        std::vector<int> idxs;
        for (int i = 0; i < static_cast<int> (entries_.size ()); ++i)
        {
            if (entries_[i].isCustom && ToWide (CategoryOf (entries_[i])) == cat)
                idxs.push_back (i);
        }
        emit (cat, idxs);
    }
}

void GHXMLEditorDialog::RefreshList (void)
{
    while (fieldsList.GetItemCount () > 0)
        fieldsList.DeleteItem (static_cast<short> (fieldsList.GetItemCount ()));

    for (size_t i = 0; i < rows_.size (); ++i)
    {
        fieldsList.AppendItem ();
        fieldsList.SetTabItemText (static_cast<short> (fieldsList.GetItemCount ()), 1, rows_[i].text);
        const short idx = static_cast<short> (i + 1);
        if (rows_[i].isHeader)
            fieldsList.SetItemColor (idx, Gfx::Color (static_cast<UChar> (105), static_cast<UChar> (105), static_cast<UChar> (105)));
        else if (rows_[i].entryIdx >= 0 && IsLink (entries_[rows_[i].entryIdx].value))
            fieldsList.SetItemColor (idx, Gfx::Color (static_cast<UChar> (0), static_cast<UChar> (90), static_cast<UChar> (180)));
    }
}

void GHXMLEditorDialog::UpdateStatus (void)
{
    if (hasDirty_)
    {
        statusText.SetText (U (L"Unsaved Project Info - click Save"));
        statusText.SetTextColor (Gfx::Color (static_cast<UChar> (190), static_cast<UChar> (20), static_cast<UChar> (20)));
    }
    else
    {
        statusText.SetText (U (L"Project Info: ") + ToUni (std::to_wstring (entries_.size ()))
            + U (L" field(s). Click a category to open it, click a field to edit it, click a link to open it."));
        statusText.SetTextColor (Gfx::Color (static_cast<UChar> (95), static_cast<UChar> (95), static_cast<UChar> (95)));
    }
    statusText.Invalidate ();
}

void GHXMLEditorDialog::ToggleCollapse (const Row& headerRow)
{
    const std::wstring cat = ToWide (headerRow.category);
    // Missing key means "collapsed" (the default), so flip from there.
    const bool currently = collapsed_.count (cat) ? collapsed_.at (cat) : true;
    collapsed_[cat] = !currently;
    RebuildRows ();
    RefreshList ();
}

int GHXMLEditorDialog::FindByDbKey (const GS::UniString& k) const
{
    const std::string want = ToAscii (k);
    for (int i = 0; i < static_cast<int> (entries_.size ()); ++i)
    {
        if (ToAscii (entries_[i].dbKey) == want)
            return i;
    }
    return -1;
}

void GHXMLEditorDialog::DoSave (void)
{
    int saved = 0;
    int failed = 0;
    for (auto& e : entries_)
    {
        if (!e.dirty)
            continue;
        if (ACAPI_AutoText_SetAnAutoText (&e.dbKey, &e.value) == NoError)
        {
            e.dirty = false;
            ++saved;
        }
        else
            ++failed;
    }

    hasDirty_ = false;
    for (const auto& e : entries_)
    {
        if (e.dirty)
        {
            hasDirty_ = true;
            break;
        }
    }

    RebuildRows ();
    RefreshList ();
    UpdateStatus ();

    if (failed > 0)
    {
        const std::wstring msg = L"Saved " + std::to_wstring (saved) + L" field(s), but "
            + std::to_wstring (failed) + L" could not be saved. Try again.";
        ::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OK | MB_ICONWARNING);
    }
}

PiFile GHXMLEditorDialog::BuildPiFile (void) const
{
    PiFile f;
    f.version = 3;
    for (const auto& e : entries_)
    {
        PiEntry pe;
        pe.uiKey = ToWide (e.uiKey);
        pe.dbKey = ToWide (e.dbKey);
        pe.value = ToWide (e.value);
        if (e.isCustom)
            f.custom.push_back (pe);
        else
            f.fixed.push_back (pe);
    }
    return f;
}

void GHXMLEditorDialog::DoExport (void)
{
    const PiFile f = BuildPiFile ();
    const std::string utf8 = WToUtf8 (PiSerializeXml (f));

    wchar_t buf [4096] = L"ProjectInfo.xml";
    OPENFILENAMEW ofn {};
    ofn.lStructSize = sizeof (ofn);
    ofn.hwndOwner = ::GetForegroundWindow ();
    ofn.lpstrFilter = L"Project Info XML (*.xml)\0*.xml\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof (buf) / sizeof (wchar_t);
    ofn.lpstrDefExt = L"xml";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (::GetSaveFileNameW (&ofn) == 0)
        return; // cancelled

    HANDLE h = ::CreateFileW (buf, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        ::MessageBoxW (::GetForegroundWindow (), L"Could not open the file for writing.", L"GH XML Editor", MB_OK | MB_ICONERROR);
        return;
    }
    const unsigned char bom [3] = { 0xEF, 0xBB, 0xBF };
    DWORD written = 0;
    ::WriteFile (h, bom, 3, &written, nullptr);
    if (!utf8.empty ())
        ::WriteFile (h, utf8.data (), static_cast<DWORD> (utf8.size ()), &written, nullptr);
    ::CloseHandle (h);

    const std::wstring msg = L"Exported " + std::to_wstring (f.fixed.size () + f.custom.size ())
        + L" field(s) to:\n" + buf;
    ::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OK | MB_ICONINFORMATION);
}

void GHXMLEditorDialog::DoImport (void)
{
    wchar_t buf [4096] {};
    OPENFILENAMEW ofn {};
    ofn.lStructSize = sizeof (ofn);
    ofn.hwndOwner = ::GetForegroundWindow ();
    ofn.lpstrFilter = L"Project Info XML (*.xml)\0*.xml\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = sizeof (buf) / sizeof (wchar_t);
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (::GetOpenFileNameW (&ofn) == 0)
        return; // cancelled

    // Read the file (UTF-8, optional BOM)
    HANDLE h = ::CreateFileW (buf, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
    {
        ::MessageBoxW (::GetForegroundWindow (), L"Could not open the file for reading.", L"GH XML Editor", MB_OK | MB_ICONERROR);
        return;
    }
    const DWORD size = ::GetFileSize (h, nullptr);
    std::vector<unsigned char> data (size);
    DWORD rd = 0;
    if (size > 0)
        ::ReadFile (h, data.data (), size, &rd, nullptr);
    ::CloseHandle (h);
    if (rd < size)
        data.resize (rd);
    if (data.size () >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF)
        data.erase (data.begin (), data.begin () + 3);
    const std::string utf8 (data.begin (), data.end ());

    PiFile f;
    std::wstring perr;
    if (!PiParseXml (Utf8ToW (utf8), f, perr))
    {
        const std::wstring msg = L"Could not parse the XML file:\n" + perr;
        ::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OK | MB_ICONERROR);
        return;
    }
    if (f.fixed.empty () && f.custom.empty ())
    {
        ::MessageBoxW (::GetForegroundWindow (), L"The file contains no fields.", L"GH XML Editor", MB_OK | MB_ICONWARNING);
        return;
    }

    int updated = 0;
    int created = 0;
    int failed = 0;

    auto applyOne = [this, &updated, &created, &failed] (const PiEntry& pe, bool isCustom) {
        const GS::UniString dbKey = ToUni (pe.dbKey);
        const GS::UniString value = ToUni (pe.value);

        int idx = FindByDbKey (dbKey);
        if (idx >= 0)
        {
            if (entries_[idx].value != value)
            {
                entries_[idx].value = value;
                entries_[idx].dirty = true;
                ++updated;
            }
            return;
        }

        if (isCustom)
        {
            // Re-create the custom field, keeping the GUID from the file when possible
            const std::string dbAscii = ToAscii (ToUni (pe.dbKey));
            const std::string guidStr = CustomGuid (dbAscii);
            GS::Guid g;
            g.Generate ();
            if (!guidStr.empty () && GS::Guid::IsGuidString (guidStr.c_str ()))
                g.ConvertFromString (guidStr.c_str ());
            const API_Guid ag = GSGuid2APIGuid (g);

            std::string name = WToUtf8 (pe.uiKey);
            if (name.empty ())
                name = "Imported field";

#pragma warning(suppress: 4996)
            if (ACAPI_AutoText_CreateAnAutoText (&ag, name.c_str ()) != NoError)
            {
                ++failed;
                return;
            }

            // Find the dbKey ArchiCAD actually assigned to the new field,
            // then store the value under that key.
            GS::Array<GS::ArrayFB<GS::UniString, 3>> customs;
            GS::UniString newDbKey;
            if (ACAPI_AutoText_GetAutoTexts (&customs, APIAutoText_Custom) == NoError)
            {
                for (const auto& t : customs)
                {
                    if (ToAscii (t[0]) == name)
                    {
                        newDbKey = t[1];
                        break;
                    }
                }
            }
            if (newDbKey.IsEmpty ()
                || (!pe.value.empty () && ACAPI_AutoText_SetAnAutoText (&newDbKey, &value) != NoError))
            {
                ++failed;
                return;
            }
            ++created;
            return;
        }

        // Standard key not present in the project: try to set it directly
        if (ACAPI_AutoText_SetAnAutoText (&dbKey, &value) != NoError)
            ++failed;
        else
            ++created;
    };

    for (const auto& pe : f.fixed)
        applyOne (pe, false);
    for (const auto& pe : f.custom)
        applyOne (pe, true);

    // Sync the in-memory model with what the project now holds
    ReloadFromProject ();
    UpdateStatus ();

    if (failed > 0)
    {
        const std::wstring msg = L"Import finished with errors.\nUpdated: " + std::to_wstring (updated)
            + L", created: " + std::to_wstring (created) + L", failed: " + std::to_wstring (failed);
        ::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OK | MB_ICONWARNING);
    }
    else
    {
        const std::wstring msg = L"Import complete.\nUpdated: " + std::to_wstring (updated)
            + L", created: " + std::to_wstring (created);
        ::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OK | MB_ICONINFORMATION);
    }
}

void GHXMLEditorDialog::DoAddField (void)
{
    m_modalOpen = true;
    AddFieldDialog dlg (ID_ADD_DIALOG);
    const bool accepted = dlg.Invoke ();
    m_modalOpen = false;
    if (!accepted)
        return;

    std::wstring wname = TrimW (ToWide (dlg.nameEdit.GetText ()));
    if (wname.empty ())
    {
        ::MessageBoxW (::GetForegroundWindow (), L"The field name is empty.", L"GH XML Editor", MB_OK | MB_ICONWARNING);
        return;
    }
    if (wname.size () > 64)
        wname = wname.substr (0, 64);

    const GS::UniString value = dlg.valueEdit.GetText ();

    GS::Guid guid;
    guid.Generate ();
    const API_Guid ag = GSGuid2APIGuid (guid);

    std::string asciiName = WToUtf8 (wname);
#pragma warning(suppress: 4996)
    if (ACAPI_AutoText_CreateAnAutoText (&ag, asciiName.c_str ()) != NoError)
    {
        ::MessageBoxW (::GetForegroundWindow (), L"Could not create the custom field.", L"GH XML Editor", MB_OK | MB_ICONERROR);
        return;
    }

    // Find the dbKey ArchiCAD assigned to the new field
    GS::Array<GS::ArrayFB<GS::UniString, 3>> customs;
    GS::UniString newDbKey;
    GS::UniString newUiKey;
    if (ACAPI_AutoText_GetAutoTexts (&customs, APIAutoText_Custom) == NoError)
    {
        for (const auto& t : customs)
        {
            if (ToAscii (t[0]) == asciiName)
            {
                newUiKey = t[0];
                newDbKey = t[1];
                break;
            }
        }
    }
    if (newDbKey.IsEmpty ())
    {
        ::MessageBoxW (::GetForegroundWindow (), L"The field was created but its key could not be read.", L"GH XML Editor", MB_OK | MB_ICONWARNING);
        ReloadFromProject ();
        UpdateStatus ();
        return;
    }

    if (!value.IsEmpty ()
        && ACAPI_AutoText_SetAnAutoText (&newDbKey, &value) != NoError)
    {
        ::MessageBoxW (::GetForegroundWindow (), L"The field was created, but its value could not be saved.", L"GH XML Editor", MB_OK | MB_ICONWARNING);
    }

    // Re-read everything so the new field appears at the end of the list
    ReloadFromProject ();
    UpdateStatus ();
}

void GHXMLEditorDialog::DoRemoveField (void)
{
    const short sel = fieldsList.GetSelectedItem ();
    if (sel <= 0 || static_cast<size_t> (sel) > rows_.size ())
        return;
    const Row& row = rows_[sel - 1];
    if (row.isHeader)
        return;
    const int idx = row.entryIdx;
    if (idx < 0 || idx >= static_cast<int> (entries_.size ()))
        return;
    const Entry& e = entries_[idx];
    if (!e.isCustom)
    {
        ::MessageBoxW (::GetForegroundWindow (),
            L"Standard Project Info fields cannot be removed.", L"GH XML Editor", MB_OK | MB_ICONINFORMATION);
        return;
    }

    const std::wstring msg = L"Remove the custom field '" + ToWide (e.uiKey) + L"' from the project?";
    if (::MessageBoxW (::GetForegroundWindow (), msg.c_str (), L"GH XML Editor", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
        return;

#pragma warning(suppress: 4996)
    if (ACAPI_AutoText_DeleteAnAutoText (ToAscii (e.dbKey).c_str ()) != NoError)
    {
        ::MessageBoxW (::GetForegroundWindow (), L"Could not remove the field.", L"GH XML Editor", MB_OK | MB_ICONERROR);
        return;
    }

    entries_.erase (entries_.begin () + idx);
    hasDirty_ = false;
    RebuildRows ();
    RefreshList ();
    UpdateStatus ();
}

void GHXMLEditorDialog::DoEditEntry (int entryIdx)
{
    if (entryIdx < 0 || entryIdx >= static_cast<int> (entries_.size ()))
        return;
    const Entry& e = entries_[entryIdx];

    m_modalOpen = true;
    EditValueDialog dlg (ID_EDIT_DIALOG);
    dlg.valueEdit.SetText (e.value);
    const bool accepted = dlg.Invoke ();
    m_modalOpen = false;
    if (!accepted)
        return;

    const GS::UniString newValue = dlg.valueEdit.GetText ();
    if (newValue == e.value)
        return;

    entries_[entryIdx].value = newValue;
    entries_[entryIdx].dirty = true;
    hasDirty_ = true;
    RebuildRows ();
    RefreshList ();
    UpdateStatus ();
}

// ---- Modal dialogs ----

GHXMLEditorDialog::EditValueDialog::EditValueDialog (short resId) :
    DG::ModalDialog (ACAPI_GetOwnResModule (), resId, ACAPI_GetOwnResModule ()),
    valueLabel (GetReference (), GhXmlRes::EditValueLabelId),
    valueEdit (GetReference (), GhXmlRes::EditValueId),
    okBtn (GetReference (), GhXmlRes::EditOkId),
    cancelBtn (GetReference (), GhXmlRes::EditCancelId)
{
    okBtn.Attach (*this);
    cancelBtn.Attach (*this);
}

void GHXMLEditorDialog::EditValueDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    const DG::ButtonItem* src = ev.GetSource ();
    if (src == &okBtn)
        PostCloseRequest (DG::ModalDialog::ModalResponse::Accept);
    else if (src == &cancelBtn)
        PostCloseRequest (DG::ModalDialog::ModalResponse::Cancel);
}

GHXMLEditorDialog::AddFieldDialog::AddFieldDialog (short resId) :
    DG::ModalDialog (ACAPI_GetOwnResModule (), resId, ACAPI_GetOwnResModule ()),
    nameLabel (GetReference (), GhXmlRes::AddNameLabelId),
    nameEdit (GetReference (), GhXmlRes::AddNameId),
    valueLabel (GetReference (), GhXmlRes::AddValueLabelId),
    valueEdit (GetReference (), GhXmlRes::AddValueId),
    okBtn (GetReference (), GhXmlRes::AddOkId),
    cancelBtn (GetReference (), GhXmlRes::AddCancelId)
{
    okBtn.Attach (*this);
    cancelBtn.Attach (*this);
}

void GHXMLEditorDialog::AddFieldDialog::ButtonClicked (const DG::ButtonClickEvent& ev)
{
    const DG::ButtonItem* src = ev.GetSource ();
    if (src == &okBtn)
        PostCloseRequest (DG::ModalDialog::ModalResponse::Accept);
    else if (src == &cancelBtn)
        PostCloseRequest (DG::ModalDialog::ModalResponse::Cancel);
}
