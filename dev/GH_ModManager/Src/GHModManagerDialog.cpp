#include "GHModManagerDialog.hpp"

#include "BM.hpp"
#include "PdfPlace.hpp"

#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <wincodec.h>
#include <string>
#include <cctype>
#include <wchar.h>
#include <algorithm>
#include <vector>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")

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

std::wstring FileExtension (const std::wstring& name)
{
    size_t dot = name.find_last_of (L'.');
    if (dot == std::wstring::npos || dot + 1 >= name.size ())
        return std::wstring ();
    std::wstring ext = name.substr (dot);
    for (wchar_t& c : ext)
        c = (wchar_t) towlower (c);
    return ext;
}

unsigned TypeBitForExtension (const std::wstring& ext)
{
    if (ext == L".mod")
        return GHModManagerDialog::TypeMod;
    if (ext == L".dwg" || ext == L".dxf")
        return GHModManagerDialog::TypeCad;
    if (ext == L".fbx" || ext == L".obj" || ext == L".stl" || ext == L".skp" || ext == L".3dm")
        return GHModManagerDialog::TypeModel;
    if (ext == L".jpg" || ext == L".jpeg" || ext == L".png")
        return GHModManagerDialog::TypeImg;
    if (ext == L".pdf")
        return GHModManagerDialog::TypePdf;
    return 0;
}

// Fill dirs/files. A file is kept when its type button is held down.
// Names keep their extension.
bool FindFolderEntries (const std::wstring& folder, unsigned types,
                        std::vector<std::wstring>& dirs, std::vector<std::wstring>& files)
{
    dirs.clear ();
    files.clear ();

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
            continue;
        }
        const unsigned bit = TypeBitForExtension (FileExtension (name));
        if (bit != 0 && (types & bit) != 0)
            files.push_back (name);
    } while (::FindNextFileW (h, &fd));
    ::FindClose (h);

    std::sort (dirs.begin (), dirs.end (), [] (const std::wstring& a, const std::wstring& b) {
        return _wcsicmp (a.c_str (), b.c_str ()) < 0;
    });
    std::sort (files.begin (), files.end (), [] (const std::wstring& a, const std::wstring& b) {
        return _wcsicmp (a.c_str (), b.c_str ()) < 0;
    });
    return true;
}

bool ImagePixelSize (const std::wstring& path, unsigned& width, unsigned& height)
{
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = ::CoCreateInstance (CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS (&factory));
    if (FAILED (hr) || factory == nullptr)
        return false;
    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromFilename (path.c_str (), nullptr, GENERIC_READ,
                                              WICDecodeMetadataCacheOnLoad, &decoder);
    bool ok = false;
    if (SUCCEEDED (hr) && decoder != nullptr) {
        IWICBitmapFrameDecode* frame = nullptr;
        if (SUCCEEDED (decoder->GetFrame (0, &frame)) && frame != nullptr) {
            UINT w = 0, h = 0;
            if (SUCCEEDED (frame->GetSize (&w, &h)) && w > 0 && h > 0) {
                width = w;
                height = h;
                ok = true;
            }
            frame->Release ();
        }
        decoder->Release ();
    }
    factory->Release ();
    return ok;
}

bool ReadWholeFile (const std::wstring& path, GSHandle& out, USize& nBytes)
{
    out = nullptr;
    nBytes = 0;
    HANDLE h = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size {};
    if (!::GetFileSizeEx (h, &size) || size.QuadPart <= 0 || size.QuadPart > 64ll * 1024 * 1024) {
        ::CloseHandle (h);
        return false;
    }
    nBytes = (USize) size.QuadPart;
    out = BMAllocateHandle (nBytes, ALLOCATE_CLEAR, 0);
    if (out == nullptr) {
        ::CloseHandle (h);
        return false;
    }
    DWORD read = 0;
    BOOL ok = ::ReadFile (h, *out, (DWORD) nBytes, &read, nullptr);
    ::CloseHandle (h);
    if (!ok || read != nBytes) {
        BMKillHandle (&out);
        nBytes = 0;
        return false;
    }
    return true;
}

std::wstring FileStem (const std::wstring& name)
{
    size_t dot = name.find_last_of (L'.');
    if (dot == std::wstring::npos)
        return name;
    return name.substr (0, dot);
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
    btnSaveSel (GetReference (), BtnSaveSelId),
    btnSaveMarquee (GetReference (), BtnSaveMarqueeId),
    btnMod (GetReference (), BtnModId),
    btnCad (GetReference (), BtnCadId),
    btnModel (GetReference (), BtnModelId),
    btnImg (GetReference (), BtnImgId),
    btnPdf (GetReference (), BtnPdfId),
    dirsList (GetReference (), DirsListId),
    modsList (GetReference (), ModsListId),
    m_currentFolder (L""),
    m_dirs (),
    m_files (),
    m_types (TypeMod),
    m_rebuilding (false),
    m_placing (false)
{
    Attach (*this);
    AttachToAllItems (*this);
    btnMod.Attach (*this);
    btnCad.Attach (*this);
    btnModel.Attach (*this);
    btnImg.Attach (*this);
    btnPdf.Attach (*this);
    BeginEventProcessing ();

    m_types = LoadTypes ();
    ApplyTypeButtons ();

    // Single full-width text column per list. Tab fields must be
    // defined explicitly - they are 1-based and text is written to
    // tab 1 (writing tab 0 silently lands nowhere).
    SetupListTabFields ();

    // Navigating the folder tree: a subfolder selection changes the path.
    dirsList.onSelectionChanged += [this] (const DG::ListBox&, const DG::ItemSelectionChangeEventArg&) {
        OnDirsSelectionChanged ();
    };

    // Double-clicking a file places it.
    modsList.onMouseDoubleClick += [this] (const DG::ListBox&, const DG::ListBoxItemMouseEventArg& ev) {
        if (ev.pressedItem != 0)
            PlaceCurrent ();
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
    bi.lpszTitle = L"Choose the folder to browse";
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
    m_files.clear ();
    folderEdit.SetText (ToUni (norm));
    folderEdit.Invalidate ();
    ReloadLists ();
    SaveLastFolder (norm);
}

void GHModManagerDialog::ReloadLists ()
{
    m_rebuilding = true;

    std::vector<std::wstring> dirs, files;
    bool ok = FindFolderEntries (m_currentFolder, m_types, dirs, files);

    if (ok) {
        // Replace the folder list. Toggling a file type and opening the
        // palette both call in here on a list that is already filled.
        m_dirs.clear ();
        if (!IsRootFolder (m_currentFolder))
            m_dirs.push_back (kDotDot);
        m_dirs.insert (m_dirs.end (), dirs.begin (), dirs.end ());
        m_files = std::move (files);
    } else {
        m_dirs.clear ();
        m_files.clear ();
    }

    // Rebuild the subfolder list.
    while (dirsList.GetItemCount () > 0)
        dirsList.DeleteItem ((short) dirsList.GetItemCount ());
    for (const auto& d : m_dirs) {
        dirsList.AppendItem ();
        dirsList.SetTabItemText ((short) dirsList.GetItemCount (), 1, ToUni (d));
    }

    while (modsList.GetItemCount () > 0)
        modsList.DeleteItem ((short) modsList.GetItemCount ());
    for (const auto& file : m_files) {
        modsList.AppendItem ();
        modsList.SetTabItemText ((short) modsList.GetItemCount (), 1, ToUni (file));
    }

    m_rebuilding = false;

    if (ok) {
        int dirCount = (int) m_dirs.size () - (IsRootFolder (m_currentFolder) ? 0 : 1);
        GS::UniString line = IntToStr (dirCount) + U (L" subfolders, ") + IntToStr ((int) m_files.size ()) + U (L" files.");
        if (m_types == 0)
            line += U (L" Press MOD, CAD, 3D, IMG or PDF to list those files.");
        SetStatus (line);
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
    if (m_rebuilding || m_placing)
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

// ------------------------------------------------------------------ place prompts
// Task dialogs stay up until the choice is made. Button ids avoid 1 and 2,
// because Escape comes back as IDCANCEL (2).

std::wstring Ampersand (const std::wstring& text)
{
    std::wstring out;
    out.reserve (text.size ());
    for (wchar_t ch : text) {
        if (ch == L'&')
            out += L"&&";
        else
            out += ch;
    }
    return out;
}

int AskButtons (const wchar_t* title, const wchar_t* instruction, const wchar_t* content,
                const std::vector<std::wstring>& labels, const std::vector<int>& ids)
{
    if (labels.empty () || labels.size () != ids.size ())
        return 0;
    INITCOMMONCONTROLSEX icc {};
    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_STANDARD_CLASSES;
    ::InitCommonControlsEx (&icc);

    std::vector<TASKDIALOG_BUTTON> buttons (labels.size ());
    for (size_t i = 0; i < labels.size (); ++i) {
        buttons[i].nButtonID = ids[i];
        buttons[i].pszButtonText = labels[i].c_str ();
    }

    TASKDIALOGCONFIG cfg {};
    cfg.cbSize = sizeof cfg;
    cfg.hwndParent = ::GetActiveWindow ();
    cfg.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_USE_COMMAND_LINKS | TDF_POSITION_RELATIVE_TO_WINDOW;
    cfg.pszWindowTitle = title;
    cfg.pszMainInstruction = instruction;
    cfg.pszContent = content;
    cfg.cButtons = (UINT) buttons.size ();
    cfg.pButtons = buttons.data ();
    cfg.nDefaultButton = ids[0];

    int pressed = 0;
    HRESULT hr = ::TaskDialogIndirect (&cfg, &pressed, nullptr, nullptr);
    if (FAILED (hr) || pressed == 0 || pressed == IDCANCEL)
        return 0;
    for (int id : ids) {
        if (id == pressed)
            return pressed;
    }
    return 0;
}

enum class LandAt { Cancel, Click, Centre, Original };

LandAt AskWhere (bool allowOriginal)
{
    std::vector<std::wstring> labels;
    std::vector<int> ids;
    labels.push_back (L"Click a point");
    ids.push_back (101);
    labels.push_back (L"Centre of this view");
    ids.push_back (102);
    const wchar_t* content = L"Centre of this view puts the file origin in the middle of the window. If the drawing sits a long way from its origin, zoom out after it lands.";
    if (allowOriginal) {
        labels.push_back (L"Original location");
        ids.push_back (103);
        content = L"Click a point, or put the file origin in the centre of this view. Original location keeps the coordinates stored in the file, which can sit off the screen until you zoom out.";
    }
    const int hit = AskButtons (L"GH Mod Manager", L"Where should it land?", content, labels, ids);
    if (hit == 101) return LandAt::Click;
    if (hit == 102) return LandAt::Centre;
    if (hit == 103) return LandAt::Original;
    return LandAt::Cancel;
}

bool AskCadScale (double& factor)
{
    const int ids[] = { 1101, 1102, 1103, 1110, 1120, 1150, 1200, 1500 };
    const wchar_t* labels[] = {
        L"1:1 as translated", L"10 times larger", L"100 times larger",
        L"1:10", L"1:20", L"1:50", L"1:100", L"1:500"
    };
    const double factors[] = { 1.0, 10.0, 100.0, 0.1, 0.05, 0.02, 0.01, 0.002 };
    std::vector<std::wstring> text;
    std::vector<int> idList;
    for (int i = 0; i < 8; ++i) {
        text.push_back (labels[i]);
        idList.push_back (ids[i]);
    }
    const int hit = AskButtons (
        L"GH Mod Manager",
        L"What scale should this drawing use?",
        L"1:1 keeps the size the DXF-DWG translator reads. 1:100 draws it a hundred times smaller. 10 times larger and 100 times larger suit a file that was saved in millimetres.",
        text, idList);
    for (int i = 0; i < 8; ++i) {
        if (hit == ids[i]) {
            factor = factors[i];
            return true;
        }
    }
    return false;
}

bool AskPdfScale (double& times)
{
    const int ids[] = { 1301, 1320, 1350, 1400, 1500 };
    const wchar_t* labels[] = { L"Printed paper size", L"1:50", L"1:100", L"1:200", L"1:500" };
    const double values[] = { 1.0, 50.0, 100.0, 200.0, 500.0 };
    std::vector<std::wstring> text;
    std::vector<int> idList;
    for (int i = 0; i < 5; ++i) {
        text.push_back (labels[i]);
        idList.push_back (ids[i]);
    }
    const int hit = AskButtons (
        L"GH Mod Manager",
        L"How big should this page be on the plan?",
        L"Printed paper size keeps the sheet at its real paper size. 1:100 makes the page a hundred times larger, which suits a sheet that was printed at 1:100 when the drawing should read at full size.",
        text, idList);
    for (int i = 0; i < 5; ++i) {
        if (hit == ids[i]) {
            times = values[i];
            return true;
        }
    }
    return false;
}

int AskPdfPage (unsigned count)
{
    if (count <= 1)
        return 0;
    unsigned start = 0;
    while (start < count) {
        unsigned shown = count - start;
        bool more = false;
        if (shown > 8) {
            shown = 8;
            more = true;
        }
        std::vector<std::wstring> labels;
        std::vector<int> ids;
        for (unsigned i = 0; i < shown; ++i) {
            labels.push_back (L"Page " + std::to_wstring (start + i + 1));
            ids.push_back (3000 + (int) (start + i + 1));
        }
        if (more) {
            labels.push_back (L"More pages");
            ids.push_back (3999);
        }
        const std::wstring content = L"This PDF has " + std::to_wstring (count) + L" pages. Archicad cannot link the PDF itself, so the page is placed as a figure.";
        const int hit = AskButtons (L"GH Mod Manager", L"Which page should be placed?", content.c_str (), labels, ids);
        if (hit == 0)
            return -1;
        if (hit == 3999) {
            start += shown;
            continue;
        }
        if (hit >= 3001)
            return hit - 3001;
        return -1;
    }
    return -1;
}

struct ModStorey
{
    short index;
    std::wstring name;
};

// Archicad 27 can place a hotlink, but the story list and
// ACAPI_Hotlink_GetHotlinkStoryInfo arrived in 28.
void ReleaseHotlinkStories (API_HotlinkNode& node)
{
#if defined (ServerMainVers_2800)
    if (node.storyInfo != nullptr)
        BMKillHandle (reinterpret_cast<GSHandle*> (&node.storyInfo));
#else
    (void) node;
#endif
}

void ReadHotlinkStories (API_HotlinkNode& node)
{
#if defined (ServerMainVers_2800)
    ACAPI_Hotlink_GetHotlinkStoryInfo (&node);
#else
    (void) node;
#endif
}

std::vector<ModStorey> ReadStoreys (const API_HotlinkNode& node)
{
    std::vector<ModStorey> storeys;
#if defined (ServerMainVers_2800)
    if (node.storyInfo == nullptr)
        return storeys;
    const Int32 bytes = BMhGetSize (reinterpret_cast<GSHandle> (node.storyInfo));
    if (bytes <= 0)
        return storeys;
    const Int32 count = bytes / (Int32) sizeof (API_StoryType);
    const API_StoryType* stories = *node.storyInfo;
    for (Int32 i = 0; i < count; ++i) {
        std::wstring name;
        for (int k = 0; k < API_UniLongNameLen && stories[i].uName[k] != 0; ++k)
            name.push_back ((wchar_t) stories[i].uName[k]);
        if (name.empty ())
            name = L"Storey " + std::to_wstring (stories[i].index);
        storeys.push_back ({ stories[i].index, name });
    }
#else
    (void) node;
#endif
    return storeys;
}

struct StoreyChoice
{
    bool cancel = false;
    bool all = true;
    short index = 0;
};

StoreyChoice AskStorey (const std::vector<ModStorey>& storeys)
{
    StoreyChoice choice;
    if (storeys.size () <= 1) {
        choice.all = storeys.empty ();
        if (storeys.size () == 1)
            choice.index = storeys[0].index;
        return choice;
    }
    std::vector<std::wstring> labels;
    std::vector<int> ids;
    labels.push_back (L"Every storey");
    ids.push_back (2000);
    const size_t shown = storeys.size () > 16 ? 16 : storeys.size ();
    for (size_t i = 0; i < shown; ++i) {
        labels.push_back (Ampersand (storeys[i].name));
        ids.push_back (2100 + (int) i);
    }
    const wchar_t* content = shown < storeys.size ()
        ? L"Every storey keeps the module on the storeys it was saved with. A single storey is brought onto the storey you are viewing. Further storeys are covered by Every storey."
        : L"Every storey keeps the module on the storeys it was saved with. A single storey is brought onto the storey you are viewing.";
    const int hit = AskButtons (L"GH Mod Manager", L"Which storey of the module?", content, labels, ids);
    if (hit == 0) {
        choice.cancel = true;
        return choice;
    }
    if (hit == 2000) {
        choice.all = true;
        return choice;
    }
    const int which = hit - 2100;
    if (which >= 0 && (size_t) which < storeys.size ()) {
        choice.all = false;
        choice.index = storeys[(size_t) which].index;
        return choice;
    }
    choice.cancel = true;
    return choice;
}

short CurrentStorey ()
{
    API_StoryInfo info {};
    if (ACAPI_ProjectSetting_GetStorySettings (&info) != NoError)
        return 0;
    const short actual = info.actStory;
    if (info.data != nullptr)
        BMKillHandle (reinterpret_cast<GSHandle*> (&info.data));
    return actual;
}

bool ViewCentre (API_Coord3D& pos)
{
    API_Box box {};
    if (ACAPI_View_GetZoom (&box, nullptr) != NoError)
        return false;
    pos.x = (box.xMin + box.xMax) * 0.5;
    pos.y = (box.yMin + box.yMax) * 0.5;
    pos.z = 0.0;
    return true;
}

void FillTransform (API_Tranmat& tm, const API_Coord3D& pos, double scale)
{
    tm = {};
    tm.tmx[0] = scale;
    tm.tmx[5] = scale;
    tm.tmx[10] = scale;
    tm.tmx[3] = pos.x;
    tm.tmx[7] = pos.y;
    tm.tmx[11] = pos.z;
}

std::wstring WithCode (const std::wstring& text, GSErrCode err)
{
    return text + L" (error " + std::to_wstring ((int) err) + L").";
}

bool QueryTranslator (bool silent, IO::Location& loc)
{
    API_ModulID mdid = { 1198731108, 1322668197 };
    GSHandle params = nullptr;
    if (ACAPI_AddOnAddOnCommunication_InitMDCLParameterList (&params) != NoError)
        return false;
    API_MDCLParameter par {};
    par.name = "Mode";
    par.type = MDCLPar_string;
    par.string_par = "Default";
    GSErrCode err = ACAPI_AddOnAddOnCommunication_AddMDCLParameter (params, &par);
    if (err == NoError)
        err = ACAPI_AddOnAddOnCommunication_Call (&mdid, (GSType) 'GDCO', 1, params, (GSPtr) &loc, silent);
    ACAPI_AddOnAddOnCommunication_FreeMDCLParameterList (&params);
    return err == NoError;
}

bool ReadTranslatorFile (const IO::Location& loc, GS::UniString& text)
{
    const std::wstring path = ToWide (loc.ToDisplayText ());
    if (path.empty ())
        return false;
    HANDLE file = ::CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size {};
    if (!::GetFileSizeEx (file, &size) || size.QuadPart <= 0 || size.QuadPart > 4ll * 1024 * 1024) {
        ::CloseHandle (file);
        return false;
    }
    std::string bytes ((size_t) size.QuadPart, '\0');
    DWORD got = 0;
    const BOOL ok = ::ReadFile (file, bytes.data (), (DWORD) bytes.size (), &got, nullptr);
    ::CloseHandle (file);
    if (!ok || got < 2)
        return false;
    bytes.resize (got);

    if ((unsigned char) bytes[0] == 0xFF && (unsigned char) bytes[1] == 0xFE) {
        std::wstring wide;
        wide.reserve ((got - 2) / 2);
        for (DWORD i = 2; i + 1 < got; i += 2)
            wide.push_back ((wchar_t) (unsigned char) bytes[i] | ((wchar_t) (unsigned char) bytes[i + 1] << 8));
        text = ToUni (wide);
        return !wide.empty ();
    }

    const char* data = bytes.data ();
    int length = (int) bytes.size ();
    if (length >= 3 && (unsigned char) data[0] == 0xEF && (unsigned char) data[1] == 0xBB && (unsigned char) data[2] == 0xBF) {
        data += 3;
        length -= 3;
    }
    int chars = ::MultiByteToWideChar (CP_UTF8, MB_ERR_INVALID_CHARS, data, length, nullptr, 0);
    UINT codePage = CP_UTF8;
    DWORD flags = MB_ERR_INVALID_CHARS;
    if (chars <= 0) {
        codePage = CP_ACP;
        flags = 0;
        chars = ::MultiByteToWideChar (codePage, flags, data, length, nullptr, 0);
    }
    if (chars <= 0)
        return false;
    std::wstring wide ((size_t) chars, L'\0');
    ::MultiByteToWideChar (codePage, flags, data, length, wide.data (), chars);
    text = ToUni (wide);
    return true;
}

bool LoadDefaultTranslator (GS::UniString& text)
{
    IO::Location loc;
    bool found = QueryTranslator (true, loc) && ReadTranslatorFile (loc, text);
    if (!found) {
        IO::Location again;
        found = QueryTranslator (false, again) && ReadTranslatorFile (again, text);
    }
    return found;
}

bool AskPoint (const wchar_t* prompt, API_Coord3D& pos, GS::UniString& fail)
{
    API_GetPointType pointInfo {};
    CopyAscii (prompt, pointInfo.prompt, sizeof (pointInfo.prompt));
    pointInfo.changeFilter = false;
    pointInfo.changePlane = false;
    GSErrCode err = ACAPI_UserInput_GetPoint (&pointInfo);
    if (err == APIERR_CANCEL) {
        fail = U (L"Placement cancelled.");
        return false;
    }
    if (err != NoError) {
        fail = U (L"Could not get the cursor point.");
        return false;
    }
    pos = pointInfo.pos;
    return true;
}

void GHModManagerDialog::PlaceHotlink (const std::wstring& filePath, const std::wstring& displayName, API_HotlinkTypeID kind)
{
    const bool xref = kind == APIHotlink_XRef;

    API_HotlinkNode node {};
    struct StoryGuard
    {
        API_HotlinkNode& node;
        ~StoryGuard ()
        {
            ReleaseHotlinkStories (node);
        }
    } guard { node };

    node.type = kind;
    node.storyRangeType = APIHotlink_AllStories;
    node.refFloorInd = 0;
    node.ownerId = 0;
    node.sourceType = APIHotlink_LocalFile;
    node.sourceLocation = new IO::Location (ToUni (filePath));
    CopyUnicode (displayName, node.name, API_UniLongNameLen);

    std::vector<ModStorey> storeys;
    if (!xref)
        ReadHotlinkStories (node);
    storeys = ReadStoreys (node);

    StoreyChoice storey;
    if (!xref) {
        storey = AskStorey (storeys);
        if (storey.cancel) {
            SetStatus (U (L"Placement cancelled."));
            return;
        }
    }

    double scale = 1.0;
    if (xref && !AskCadScale (scale)) {
        SetStatus (U (L"Placement cancelled."));
        return;
    }

    const LandAt land = AskWhere (true);
    if (land == LandAt::Cancel) {
        SetStatus (U (L"Placement cancelled."));
        return;
    }

    API_Coord3D pos {};
    if (land == LandAt::Click) {
        SetStatus (ToUni (std::wstring (L"Click the plan to place '") + displayName + L"'."));
        GS::UniString fail;
        if (!AskPoint (xref ? L"Click the plan to place the drawing" : L"Click the plan to place the mod", pos, fail)) {
            SetStatus (fail);
            return;
        }
    } else if (land == LandAt::Centre) {
        if (!ViewCentre (pos)) {
            SetStatus (U (L"Could not read the centre of this view."));
            return;
        }
    }

    GS::UniString translator;
    const bool haveTranslator = xref && LoadDefaultTranslator (translator);

    if (!xref) {
        node.storyRangeType = storey.all ? APIHotlink_AllStories : APIHotlink_SingleStory;
        node.refFloorInd = storey.all ? 0 : storey.index;
    }
    if (haveTranslator)
        node.userData.translatorContent = &translator;
    const GSErrCode nodeErr = ACAPI_Hotlink_CreateHotlinkNode (&node);
    node.userData.translatorContent = nullptr;
    if (nodeErr != NoError) {
        std::wstring why = xref
            ? (haveTranslator
                ? L"Archicad could not place that drawing. The DXF-DWG translator may have refused it"
                : L"Archicad could not place that drawing, and the DXF-DWG translator did not attach")
            : L"Could not place that module";
        SetStatus (ToUni (WithCode (why, nodeErr)));
        return;
    }

    const short hostStorey = CurrentStorey ();
    API_Element element {};
    element.header.type = API_HotlinkID;
    element.header.layer = APIApplicationLayerAttributeIndex;
    element.header.floorInd = hostStorey;
    element.hotlink.type = kind;
    element.hotlink.hotlinkNodeGuid = node.guid;
    element.hotlink.floorDifference = (!xref && !storey.all) ? (short) ((int) hostStorey - (int) storey.index) : 0;
    element.hotlink.ignoreTopFloorLinks = true;
    element.hotlink.relinkWallOpenings = false;
    element.hotlink.adjustLevelDiffs = false;
    FillTransform (element.hotlink.transformation, pos, scale);

    const wchar_t* undo = xref ? L"GH Mod Manager - Place drawing" : L"GH Mod Manager - Place mod";
    const GSErrCode elemErr = ACAPI_CallUndoableCommand (U (undo), [&] () -> GSErrCode {
        return ACAPI_Element_Create (&element, nullptr);
    });
    if (elemErr != NoError) {
        SetStatus (ToUni (WithCode (L"The file was read, but it could not be dropped on the plan", elemErr)));
        return;
    }

    std::wstring done = L"Placed '" + displayName + L"'";
    if (xref)
        done += L" as a drawing at the scale you picked.";
    else if (storey.all)
        done += L" on the module's own storeys. Change storey if you cannot see it.";
    else
        done += L" on this storey.";
    if (land == LandAt::Original)
        done += L" It uses the file's own coordinates, so zoom out if it is off the screen.";
    else if (land == LandAt::Centre)
        done += L" Its origin is in the centre of this view.";
    SetStatus (ToUni (done));
}

bool GHModManagerDialog::PlacePicture (const std::wstring& filePath, const std::wstring& fileName, bool png, double modelWidth, double modelHeight, const API_Coord3D* at)
{
    API_Coord3D pos {};
    if (at != nullptr) {
        pos = *at;
    } else {
        SetStatus (ToUni (std::wstring (L"Click the plan to place '") + fileName + L"'."));
        GS::UniString fail;
        if (!AskPoint (L"Click the plan to place the image", pos, fail)) {
            SetStatus (fail);
            return false;
        }
    }

    unsigned width = 400, height = 300;
    ImagePixelSize (filePath, width, height);
    if (width > 16000)
        width = 16000;
    if (height > 16000)
        height = 16000;

    GSHandle bytes = nullptr;
    USize nBytes = 0;
    if (!ReadWholeFile (filePath, bytes, nBytes)) {
        SetStatus (U (L"Could not read that image. It needs to be under 64 MB."));
        return false;
    }

    API_Element element {};
    element.header.type = API_PictureID;
    ACAPI_Element_GetDefaults (&element, nullptr);
    element.picture.mirrored = false;
    element.picture.destBox.xMin = pos.x;
    element.picture.destBox.yMin = pos.y;
    element.picture.pixelSizeX = (short) width;
    element.picture.pixelSizeY = (short) height;
    element.picture.rotAngle = 0.0;
    element.picture.anchorPoint = APIAnc_LB;
    element.picture.storageFormat = png ? APIPictForm_PNG : APIPictForm_JPEG;
    element.picture.transparent = false;
    if (modelWidth > 0.0 && modelHeight > 0.0) {
        element.picture.usePixelSize = false;
        element.picture.destBox.xMax = pos.x + modelWidth;
        element.picture.destBox.yMax = pos.y + modelHeight;
    } else {
        element.picture.usePixelSize = true;
    }
    CopyUnicode (FileStem (fileName), element.picture.pictName, API_UniLongNameLen);

    API_ElementMemo memo {};
    memo.pictHdl = bytes;

    const GSErrCode cerr = ACAPI_CallUndoableCommand (U (L"GH Mod Manager - Place image"), [&] () -> GSErrCode {
        return ACAPI_Element_Create (&element, &memo);
    });
    ACAPI_DisposeElemMemoHdls (&memo);

    if (cerr == NoError) {
        SetStatus (ToUni (std::wstring (L"Placed '") + fileName + L"' as a figure."));
        return true;
    }
    SetStatus (ToUni (WithCode (L"Could not place '" + fileName + L"' as a figure", cerr)));
    return false;
}

void GHModManagerDialog::PlacePdf (const std::wstring& filePath, const std::wstring& fileName)
{
    SetStatus (ToUni (std::wstring (L"Reading '") + fileName + L"'."));

    wchar_t tempDir[MAX_PATH] {};
    wchar_t tempFile[MAX_PATH] {};
    if (::GetTempPathW (MAX_PATH, tempDir) == 0 || ::GetTempFileNameW (tempDir, L"ghm", 0, tempFile) == 0) {
        SetStatus (U (L"Could not make a temporary picture for that page."));
        return;
    }
    struct TempFile
    {
        std::wstring path;
        ~TempFile ()
        {
            if (!path.empty ())
                ::DeleteFileW (path.c_str ());
        }
    } temp;
    temp.path = tempFile;

    // Count first so the page prompt can come up before the page is drawn.
    PdfPageRaster probe = RasterisePdfPage (filePath, 0, tempFile, false);
    if (probe.pageCount == 0) {
        SetStatus (ToUni (probe.error.empty () ? std::wstring (L"Could not read that PDF.") : probe.error));
        return;
    }

    int pageIndex = 0;
    if (probe.pageCount > 1) {
        pageIndex = AskPdfPage (probe.pageCount);
        if (pageIndex < 0) {
            SetStatus (U (L"Placement cancelled."));
            return;
        }
    }

    double times = 1.0;
    if (!AskPdfScale (times)) {
        SetStatus (U (L"Placement cancelled."));
        return;
    }
    const LandAt land = AskWhere (false);
    if (land == LandAt::Cancel) {
        SetStatus (U (L"Placement cancelled."));
        return;
    }

    SetStatus (ToUni (L"Reading page " + std::to_wstring (pageIndex + 1) + L" of '" + fileName + L"'."));
    ::DeleteFileW (tempFile);
    PdfPageRaster page = RasterisePdfPage (filePath, (unsigned) pageIndex, tempFile, true);
    if (!page.ok) {
        SetStatus (ToUni (page.error.empty () ? std::wstring (L"Could not draw that page.") : page.error));
        return;
    }

    API_Coord3D pos {};
    if (land == LandAt::Centre) {
        if (!ViewCentre (pos)) {
            SetStatus (U (L"Could not read the centre of this view."));
            return;
        }
    } else {
        SetStatus (ToUni (std::wstring (L"Click the plan to place page ") + std::to_wstring (pageIndex + 1) + L" of '" + fileName + L"'."));
        GS::UniString fail;
        if (!AskPoint (L"Click the plan to place the PDF page", pos, fail)) {
            SetStatus (fail);
            return;
        }
    }

    const double width = page.widthMetres * times;
    const double height = page.heightMetres * times;
    const std::wstring figureName = FileStem (fileName) + L" p" + std::to_wstring (pageIndex + 1);
    if (!PlacePicture (temp.path, figureName + L".png", true, width, height, &pos))
        return;

    std::wstring done = L"Placed page " + std::to_wstring (pageIndex + 1) + L" of '" + fileName + L"' as a figure. Archicad cannot link a PDF from here, so this is the page as a picture";
    if (times == 1.0)
        done += L" at paper size.";
    else
        done += L" at 1:" + std::to_wstring ((int) times) + L".";
    SetStatus (ToUni (done));
}

void GHModManagerDialog::PlaceCurrent ()
{
    if (m_placing)
        return;
    short sel = modsList.GetSelectedItem ();
    if (sel <= 0 || (UIndex) sel > m_files.size ()) {
        SetStatus (U (L"Select a file first, or double-click it."));
        return;
    }
    const std::wstring fileName = m_files[sel - 1];
    const std::wstring filePath = m_currentFolder + L"\\" + fileName;
    if (::GetFileAttributesW (filePath.c_str ()) == INVALID_FILE_ATTRIBUTES) {
        SetStatus (ToUni (std::wstring (L"'") + fileName + L"' is no longer in this folder. Press Refresh."));
        return;
    }

    m_placing = true;
    struct ResetPlacing
    {
        bool& flag;
        ~ResetPlacing () { flag = false; }
    } reset { m_placing };

    const std::wstring ext = FileExtension (fileName);
    if (ext == L".mod")
        PlaceHotlink (filePath, FileStem (fileName), APIHotlink_Module);
    else if (ext == L".dwg" || ext == L".dxf")
        PlaceHotlink (filePath, FileStem (fileName), APIHotlink_XRef);
    else if (ext == L".jpg" || ext == L".jpeg")
        PlacePicture (filePath, fileName, false);
    else if (ext == L".png")
        PlacePicture (filePath, fileName, true);
    else if (ext == L".pdf")
        PlacePdf (filePath, fileName);
    else
        SetStatus (U (L"Bring the 3D file in through Archicad. FBX, OBJ, STL, SketchUp and Rhino sit in the list so they can be found."));
}

void DisposeMarquee (API_SelectionInfo& info)
{
    if (info.marquee.coords != nullptr)
        BMKillHandle (reinterpret_cast<GSHandle*> (&info.marquee.coords));
}

void GHModManagerDialog::SaveModuleFile (bool marquee)
{
    API_SelectionInfo info {};
    GS::Array<API_Neig> neigs;
    GSErrCode err = ACAPI_Selection_Get (&info, &neigs, true, true, API_InsidePartially);
    const bool isMarquee = info.typeID == API_MarqueePoly || info.typeID == API_MarqueeHorBox || info.typeID == API_MarqueeRotBox;
    const bool isElems = info.typeID == API_SelElems;

    if (marquee && !isMarquee) {
        DisposeMarquee (info);
        SetStatus (U (L"Draw a marquee on the plan first, then press Save marquee."));
        return;
    }
    if (!marquee && !isElems) {
        DisposeMarquee (info);
        SetStatus (U (L"Select the elements first, then press Save selection. A marquee uses Save marquee."));
        return;
    }
    if (err != NoError && err != APIERR_NOSEL) {
        DisposeMarquee (info);
        SetStatus (U (L"Could not read the selection."));
        return;
    }

    GS::Array<API_Elem_Head> heads;
    std::vector<API_Guid> seen;
    for (UIndex i = 0; i < neigs.GetSize (); ++i) {
        const API_Guid guid = neigs[i].guid;
        bool already = false;
        for (const API_Guid& known : seen) {
            if (known == guid) {
                already = true;
                break;
            }
        }
        if (already || guid == APINULLGuid)
            continue;
        seen.push_back (guid);
        API_Elem_Head head {};
        head.guid = guid;
        ACAPI_Element_NeigIDToElemType (neigs[i].neigID, head.type);
        heads.Push (head);
    }
    DisposeMarquee (info);

    if (heads.IsEmpty ()) {
        SetStatus (marquee ? U (L"Nothing inside the marquee to save.") : U (L"Nothing selected to save."));
        return;
    }

    wchar_t chosen [MAX_PATH] = L"New module.mod";
    OPENFILENAMEW ofn {};
    ofn.lStructSize = sizeof (ofn);
    ofn.lpstrFilter = L"Archicad module (*.mod)\0*.mod\0";
    ofn.lpstrFile = chosen;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = m_currentFolder.empty () ? nullptr : m_currentFolder.c_str ();
    ofn.lpstrTitle = marquee ? L"Save marquee as a module" : L"Save selection as a module";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    ofn.lpstrDefExt = L"mod";
    if (!::GetSaveFileNameW (&ofn))
        return;

    std::wstring path = chosen;
    IO::Location location (ToUni (path));
    err = ACAPI_ProjectOperation_SaveAsModuleFile (&location, &heads);
    if (err != NoError) {
        SetStatus (U (L"Could not write the MOD. The plan window needs to be a floor plan, section or detail, with elements that can go in a module."));
        return;
    }
    const size_t slash = path.find_last_of (L"\\/");
    const std::wstring folder = slash == std::wstring::npos ? std::wstring () : path.substr (0, slash);
    const std::wstring name = slash == std::wstring::npos ? path : path.substr (slash + 1);
    if (!folder.empty () && _wcsicmp (folder.c_str (), m_currentFolder.c_str ()) == 0)
        ReloadLists ();
    SetStatus (ToUni (std::wstring (L"Saved ") + name + L"."));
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
    if (m_placing)
        return;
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
        PlaceCurrent ();
    } else if (src == &btnSaveSel) {
        SaveModuleFile (false);
    } else if (src == &btnSaveMarquee) {
        SaveModuleFile (true);
    }
}

void GHModManagerDialog::ApplyTypeButtons ()
{
    btnMod.SetState ((m_types & TypeMod) != 0);
    btnCad.SetState ((m_types & TypeCad) != 0);
    btnModel.SetState ((m_types & TypeModel) != 0);
    btnImg.SetState ((m_types & TypeImg) != 0);
    btnPdf.SetState ((m_types & TypePdf) != 0);
}

void GHModManagerDialog::CheckItemChanged (const DG::CheckItemChangeEvent& ev)
{
    if (m_placing)
        return;
    const DG::Item* src = ev.GetSource ();
    if (src != &btnMod && src != &btnCad && src != &btnModel && src != &btnImg && src != &btnPdf)
        return;
    unsigned types = 0;
    if (btnMod.IsChecked ()) types |= TypeMod;
    if (btnCad.IsChecked ()) types |= TypeCad;
    if (btnModel.IsChecked ()) types |= TypeModel;
    if (btnImg.IsChecked ()) types |= TypeImg;
    if (btnPdf.IsChecked ()) types |= TypePdf;
    m_types = types;
    SaveTypes (m_types);
    ReloadLists ();
}

unsigned GHModManagerDialog::LoadTypes () const
{
    wchar_t appData [MAX_PATH] {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return TypeMod;
    std::wstring file = appData;
    file += L"\\GRAPHISOFT\\GH Mod Manager\\show-types.txt";
    HANDLE h = ::CreateFileW (file.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        char buf [8] {};
        DWORD n = 0;
        ::ReadFile (h, buf, 5, &n, nullptr);
        ::CloseHandle (h);
        if (n >= 5) {
            unsigned types = 0;
            if (buf[0] == '1') types |= TypeMod;
            if (buf[1] == '1') types |= TypeCad;
            if (buf[2] == '1') types |= TypeModel;
            if (buf[3] == '1') types |= TypeImg;
            if (buf[4] == '1') types |= TypePdf;
            return types;
        }
    }
    file = appData;
    file += L"\\GRAPHISOFT\\GH Mod Manager\\show-other.txt";
    h = ::CreateFileW (file.c_str (), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return TypeMod;
    char ch = 0;
    DWORD n = 0;
    ::ReadFile (h, &ch, 1, &n, nullptr);
    ::CloseHandle (h);
    if (n == 1 && ch == '1')
        return TypeMod | TypeCad | TypeModel | TypeImg | TypePdf;
    return TypeMod;
}

void GHModManagerDialog::SaveTypes (unsigned types) const
{
    wchar_t appData [MAX_PATH] {};
    if (::GetEnvironmentVariableW (L"APPDATA", appData, MAX_PATH) == 0)
        return;
    std::wstring dir = appData;
    dir += L"\\GRAPHISOFT\\GH Mod Manager";
    ::CreateDirectoryW (dir.c_str (), nullptr);
    std::wstring file = dir + L"\\show-types.txt";
    HANDLE h = ::CreateFileW (file.c_str (), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;
    char buf [5] = {
        (types & TypeMod) ? '1' : '0',
        (types & TypeCad) ? '1' : '0',
        (types & TypeModel) ? '1' : '0',
        (types & TypeImg) ? '1' : '0',
        (types & TypePdf) ? '1' : '0'
    };
    DWORD written = 0;
    ::WriteFile (h, buf, 5, &written, nullptr);
    ::CloseHandle (h);
}
