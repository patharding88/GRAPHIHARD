#include "GHYouTubeDialog.hpp"

#include "DGModule.hpp"
#include "DG.h"
#include "ResourceIds.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>
#include <fstream>
#include <string>

static const GS::Guid gGHYouTubePaletteGuid ("9A4C2E7B-5D1F-4B6A-8E3C-2F7D9A0B4C5E");

// First launch, and Reset YouTube, open on YouTube's first video. It is
// short and always embeddable, so the palette comes back to a player
// instead of whatever page was left on screen.
static const wchar_t* kStarterId = L"jNQXAC9IVRw";

// --- Last-video persistence ----------------------------------------------------
// Stored per user under %APPDATA%\GRAPHISOFT\GH YouTube\last-url.txt so it
// survives updates and reinstalls.

namespace {

std::wstring SavedUrlPath ()
{
    std::wstring appData;
    const DWORD needed = ::GetEnvironmentVariableW (L"APPDATA", nullptr, 0);
    if (needed > 1) {
        appData.resize (needed - 1);
        ::GetEnvironmentVariableW (L"APPDATA", &appData[0], needed);
    }
    if (appData.empty ())
        return std::wstring ();
    ::CreateDirectoryW ((appData + L"\\GRAPHISOFT").c_str (), nullptr);
    ::CreateDirectoryW ((appData + L"\\GRAPHISOFT\\GH YouTube").c_str (), nullptr);
    return appData + L"\\GRAPHISOFT\\GH YouTube\\last-url.txt";
}

bool TakeVideoId (const std::wstring& url, size_t pos, std::wstring& id)
{
    if (pos >= url.size ())
        return false;
    std::wstring out;
    for (size_t i = pos; i < url.size (); ++i) {
        const wchar_t c = url[i];
        const bool ok = (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
                        (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
        if (!ok)
            break;
        out.push_back (c);
    }
    if (out.size () != 11)
        return false;
    id.swap (out);
    return true;
}

// Pull a video id out of an embed, watch, shorts, live or youtu.be link.
// Anything else (a YouTube app, a Google page, some other site) is refused
// so the palette cannot wander off and then reopen on that page.
bool ExtractVideoId (const std::wstring& url, std::wstring& id)
{
    std::wstring lower = url;
    for (wchar_t& c : lower)
        c = (wchar_t) towlower (c);

    const wchar_t* marks[] = { L"/embed/", L"/shorts/", L"/live/", L"youtu.be/" };
    for (const wchar_t* mark : marks) {
        const size_t at = lower.find (mark);
        if (at != std::wstring::npos && TakeVideoId (url, at + wcslen (mark), id))
            return true;
    }
    size_t search = 0;
    while (search < lower.size ()) {
        const size_t at = lower.find (L"v=", search);
        if (at == std::wstring::npos)
            break;
        if (TakeVideoId (url, at + 2, id))
            return true;
        search = at + 2;
    }
    return false;
}

// The watch page, its pictures and the consent wall. Archicad's browser
// leaves a local page (127.0.0.1 or a file) as a blank white palette, so the
// player has to be a normal YouTube address.
bool IsYouTubeFamily (const std::wstring& url)
{
    std::wstring lower = url;
    for (wchar_t& c : lower)
        c = (wchar_t) towlower (c);
    const wchar_t* marks[] = {
        L"youtube.com", L"youtu.be", L"youtube-nocookie.com",
        L"ytimg.com", L"ggpht.com", L"googlevideo.com",
        L"gstatic.com", L"googleapis.com", L"googleusercontent.com",
        L"accounts.google.com"
    };
    for (const wchar_t* mark : marks) {
        if (lower.find (mark) != std::wstring::npos)
            return true;
    }
    return false;
}

std::wstring WatchUrl (const std::wstring& videoId)
{
    return L"https://www.youtube.com/watch?v=" + videoId;
}

GS::UniString ReadSavedUrl ();

void WriteSavedId (const std::wstring& id)
{
    const std::wstring path = SavedUrlPath ();
    if (path.empty ())
        return;
    std::wofstream out (path, std::ios::trunc);
    if (out)
        out << id;
}

std::wstring ReadSavedId ()
{
    const GS::UniString saved = ReadSavedUrl ();
    if (saved.IsEmpty ())
        return std::wstring ();
    const std::wstring text = GS::ToWString (saved);
    std::wstring id;
    if (TakeVideoId (text, 0, id))
        return id;
    if (ExtractVideoId (text, id))
        return id;
    return std::wstring ();
}

GS::UniString ReadSavedUrl ()
{
    const std::wstring path = SavedUrlPath ();
    if (path.empty ())
        return GS::UniString ();
    std::wifstream in (path);
    if (!in)
        return GS::UniString ();
    std::wstring url;
    std::getline (in, url);
    while (!url.empty () && (url.back () == L'\r' || url.back () == L'\n' || url.back () == L' '))
        url.pop_back ();
    if (url.empty ())
        return GS::UniString ();
    return GS::UniString (url.c_str ());
}

void WriteSavedUrl (const GS::UniString& url)
{
    const std::wstring path = SavedUrlPath ();
    if (path.empty ())
        return;
    std::wofstream out (path, std::ios::trunc);
    if (out)
        out << GS::ToWString (url);
}

} // namespace

const GS::Guid& GHYouTubeDialog::PaletteGuid ()
{
    return gGHYouTubePaletteGuid;
}

Int32 GHYouTubeDialog::PaletteRefId ()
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
    return dir + L"\\GHYouTube.open";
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
    const int n = ::wsprintfA (line, "%02u:%02u:%02u GHYouTube %s\r\n",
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

GSErrCode GHYouTubeDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
{
    if (referenceID == PaletteRefId ()) {
        switch (messageID) {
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
            case APIPalMsg_DisableItems_Begin:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().DisableItems ();
                break;
            case APIPalMsg_DisableItems_End:
                if (HasInstance () && GetInstance ().IsVisible ())
                    GetInstance ().EnableItems ();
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

bool GHYouTubeDialog::HasInstance ()
{
    return instance != nullptr;
}

void GHYouTubeDialog::CreateInstance ()
{
    if (!HasInstance ()) {
        instance = new GHYouTubeDialog ();
        ACAPI_KeepInMemory (true);
    }
}

GHYouTubeDialog& GHYouTubeDialog::GetInstance ()
{
    DBASSERT (HasInstance ());
    return *instance;
}

void GHYouTubeDialog::DestroyInstance ()
{
    instance = nullptr;
}

// --- Constructor / destructor ------------------------------------------------

GS::Ref<GHYouTubeDialog> GHYouTubeDialog::instance;

GHYouTubeDialog::GHYouTubeDialog () :
    DG::Palette (ACAPI_GetOwnResModule (), ID_PALETTE, ACAPI_GetOwnResModule (), PaletteGuid ()),
    browser (GetReference (), BrowserId)
{
    Attach (*this);
    BeginEventProcessing ();

    // Stay on YouTube. A link that leaves for some other website is refused,
    // and if it gets through anyway the palette comes back to the video.
    browser.onUrlWillChange += [this] (const DG::BrowserBase&, const DG::BrowserURLChangeArg& arg) -> bool
    {
        if (quieting)
            return true;
        const std::wstring url = GS::ToWString (arg.newURL);
        if (IsYouTubeFamily (url))
            return true;
        std::wstring id;
        if (ExtractVideoId (url, id))
            ShowVideo (id);
        return false;
    };
    browser.onUrlChanged += [this] (const DG::BrowserBase&, const DG::BrowserURLChangeArg& arg)
    {
        if (restoring || quieting)
            return;
        const std::wstring url = GS::ToWString (arg.newURL);
        std::wstring id;
        if (IsYouTubeFamily (url)) {
            if (ExtractVideoId (url, id)) {
                currentVideoId = id;
                playerShowing = true;
                WriteSavedId (id);
            }
            return;
        }
        playerShowing = false;
        ShowVideo (currentVideoId.empty () ? std::wstring (kStarterId) : currentVideoId);
    };

    LoadCurrentVideo ();
}

GHYouTubeDialog::~GHYouTubeDialog ()
{
    EndEventProcessing ();
}

// --- Show / hide ---------------------------------------------------------------

void GHYouTubeDialog::NoteAppQuit ()
{
    appQuitting = true;
    TraceStartup ("quit");
    LoadIntent ();
    if (paletteLeftOpen)
        SaveOpenState (true);
}

void GHYouTubeDialog::RestoreIfLeftOpen ()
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

void GHYouTubeDialog::ShowPalette ()
{
    paletteLeftOpen = true;
    intentLoaded = true;
    SaveOpenState (true);
    TraceStartup ("Show()");
    const bool bringVideoBack = quieting || !playerShowing;
    quieting = false;
    Show ();
    SetMenuChecked (true);
    if (!bringVideoBack)
        return;
    std::wstring id = currentVideoId.empty () ? ReadSavedId () : currentVideoId;
    if (id.empty ())
        id = kStarterId;
    currentVideoId.clear ();
    playerShowing = false;
    ShowVideo (id);
}

void GHYouTubeDialog::StopPlayback ()
{
    quieting = true;
    playerShowing = false;
    browser.StopLoad ();
    browser.ExecuteJS (GS::UniString (
        L"(function(){"
        L"var media=document.querySelectorAll('video,audio');"
        L"for(var i=0;i<media.length;i++){try{media[i].pause();media[i].muted=true;media[i].volume=0;}catch(e){}}"
        L"var player=document.getElementById('movie_player');"
        L"if(player&&player.pauseVideo){try{player.pauseVideo();}catch(e){}}"
        L"if(player&&player.mute){try{player.mute();}catch(e){}}"
        L"})();"));
    browser.LoadHTML (GS::UniString (L"<html><body style=\"margin:0;background:#111\"></body></html>"));
    browser.LoadURL (GS::UniString (L"about:blank"));
}

void GHYouTubeDialog::HidePalette ()
{
    if (!quieting)
        StopPlayback ();
    Hide ();
    SetMenuChecked (false);
}

bool GHYouTubeDialog::IsShownOnScreen () const
{
    HWND hwnd = reinterpret_cast<HWND> (GetWindow ());
    return hwnd != nullptr && ::IsWindowVisible (hwnd) != FALSE;
}

void GHYouTubeDialog::CloseByUser ()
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

void GHYouTubeDialog::ToggleFromMenu ()
{
    if (!HasInstance ())
        CreateInstance ();
    if (GetInstance ().IsShownOnScreen ())
        GetInstance ().CloseByUser ();
    else
        GetInstance ().ShowPalette ();
}

// --- Auto-load -----------------------------------------------------------------

void GHYouTubeDialog::ShowVideo (const std::wstring& videoId)
{
    if (videoId.size () != 11 || restoring)
        return;
    if (videoId == currentVideoId && playerShowing)
        return;
    currentVideoId = videoId;
    playerShowing = true;
    WriteSavedId (videoId);
    restoring = true;
    browser.LoadURL (GS::UniString (WatchUrl (videoId).c_str ()));
    restoring = false;
}

void GHYouTubeDialog::LoadCurrentVideo ()
{
    std::wstring id = ReadSavedId ();
    if (id.empty ())
        id = kStarterId;
    currentVideoId.clear ();
    playerShowing = false;
    ShowVideo (id);
}

void GHYouTubeDialog::ResetPlayer ()
{
    WriteSavedId (kStarterId);
    if (!HasInstance ())
        CreateInstance ();
    else
        GetInstance ().LoadCurrentVideo ();
    GetInstance ().ShowPalette ();
}

// --- Panel observers -------------------------------------------------------------

void GHYouTubeDialog::PanelCloseRequested (const DG::PanelCloseRequestEvent&, bool* accepted)
{
    // Closing hides the palette. The page is cleared first so the video
    // does not keep playing after the palette has gone.
    CloseByUser ();
    *accepted = true;
}

void GHYouTubeDialog::PanelOpened (const DG::PanelOpenEvent&)
{
    SetClientSize (GetOriginalClientWidth (), GetOriginalClientHeight ());
}

void GHYouTubeDialog::PanelResized (const DG::PanelResizeEvent& ev)
{
    BeginMoveResizeItems ();
    browser.Resize (ev.GetHorizontalChange (), ev.GetVerticalChange ());
    EndMoveResizeItems ();
}
