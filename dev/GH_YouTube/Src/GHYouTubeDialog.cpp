#include <cstring>

#include "GHYouTubeDialog.hpp"

#include "DGModule.hpp"
#include "DG.h"
#include "ResourceIds.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>
#include <fstream>
#include <string>

#pragma comment(lib, "ws2_32.lib")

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

std::wstring PlayerHtmlPath ()
{
    const std::wstring urlPath = SavedUrlPath ();
    const size_t slash = urlPath.find_last_of (L'\\');
    if (slash == std::wstring::npos)
        return std::wstring ();
    return urlPath.substr (0, slash) + L"\\player.html";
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

bool IsEmbedUrl (const std::wstring& url)
{
    std::wstring lower = url;
    for (wchar_t& c : lower)
        c = (wchar_t) towlower (c);
    return lower.find (L"youtube.com/embed/") != std::wstring::npos ||
           lower.find (L"youtube-nocookie.com/embed/") != std::wstring::npos;
}

bool IsPlayerPage (const std::wstring& url)
{
    std::wstring lower = url;
    for (wchar_t& c : lower)
        c = (wchar_t) towlower (c);
    return lower.find (L"127.0.0.1") != std::wstring::npos ||
           lower.find (L"player.html") != std::wstring::npos;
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

std::wstring FileUrl (const std::wstring& path)
{
    std::wstring url = L"file:///";
    for (wchar_t c : path) {
        if (c == L'\\')
            url.push_back (L'/');
        else if (c == L' ')
            url += L"%20";
        else
            url.push_back (c);
    }
    return url;
}

// YouTube drops the picture a few seconds in when the embed has no web
// address of its own (a file page, or the embed as the whole palette).
// A page on 127.0.0.1 gives the iframe a normal referrer. The thread stays
// parked for the life of Archicad.
static CRITICAL_SECTION gIdCs;
static bool gIdCsReady = false;
static char gServedId[12] = "jNQXAC9IVRw";
static SOCKET gListenSock = INVALID_SOCKET;
static volatile LONG gServerPort = 0;

void EnsureIdLock ()
{
    if (gIdCsReady)
        return;
    InitializeCriticalSection (&gIdCs);
    gIdCsReady = true;
}

void SetServedId (const std::wstring& id)
{
    if (id.size () != 11)
        return;
    EnsureIdLock ();
    char narrow[12];
    for (int i = 0; i < 11; ++i)
        narrow[i] = (char) id[(size_t) i];
    narrow[11] = 0;
    EnterCriticalSection (&gIdCs);
    memcpy (gServedId, narrow, 12);
    LeaveCriticalSection (&gIdCs);
}

std::string HtmlForServedId ()
{
    char id[12];
    EnterCriticalSection (&gIdCs);
    memcpy (id, gServedId, 12);
    LeaveCriticalSection (&gIdCs);
    return std::string (
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"referrer\" content=\"strict-origin-when-cross-origin\">"
        "<style>html,body{margin:0;height:100%;background:#000}"
        "iframe{border:0;width:100%;height:100%}</style></head><body>"
        "<iframe src=\"https://www.youtube-nocookie.com/embed/") +
        id +
        "?autoplay=1&rel=0&modestbranding=1&playsinline=1\" "
        "referrerpolicy=\"strict-origin-when-cross-origin\" "
        "allow=\"autoplay; encrypted-media; picture-in-picture; fullscreen\" "
        "allowfullscreen></iframe></body></html>";
}

DWORD WINAPI PlayerServerThread (LPVOID)
{
    for (;;) {
        SOCKET client = accept (gListenSock, nullptr, nullptr);
        if (client == INVALID_SOCKET)
            continue;
        char req[512];
        recv (client, req, sizeof (req) - 1, 0);
        const std::string html = HtmlForServedId ();
        const std::string resp =
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/html; charset=utf-8\r\n"
            "Cache-Control: no-store\r\n"
            "Connection: close\r\n"
            "Content-Length: " + std::to_string (html.size ()) + "\r\n\r\n" +
            html;
        send (client, resp.data (), (int) resp.size (), 0);
        closesocket (client);
    }
}

int EnsurePlayerServer ()
{
    if (gServerPort != 0)
        return (int) gServerPort;
    EnsureIdLock ();
    WSADATA wsa;
    if (WSAStartup (MAKEWORD (2, 2), &wsa) != 0)
        return 0;
    SOCKET sock = socket (AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET)
        return 0;
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl (INADDR_LOOPBACK);
    addr.sin_port = 0;
    if (bind (sock, (sockaddr*) &addr, sizeof (addr)) != 0) {
        closesocket (sock);
        return 0;
    }
    int len = sizeof (addr);
    if (getsockname (sock, (sockaddr*) &addr, &len) != 0 || listen (sock, 4) != 0) {
        closesocket (sock);
        return 0;
    }
    gListenSock = sock;
    gServerPort = (LONG) ntohs (addr.sin_port);
    HANDLE thread = CreateThread (nullptr, 0, PlayerServerThread, nullptr, 0, nullptr);
    if (thread == nullptr) {
        closesocket (sock);
        gListenSock = INVALID_SOCKET;
        gServerPort = 0;
        return 0;
    }
    CloseHandle (thread);
    return (int) gServerPort;
}

bool WritePlayerHtml (const std::wstring& videoId)
{
    const std::wstring path = PlayerHtmlPath ();
    if (path.empty () || videoId.size () != 11)
        return false;
    // A local page with the embed inside an iframe. Loading the embed as
    // the whole page makes YouTube report a player error after a few
    // seconds, and links in that page (apps, accounts, other sites) replace
    // the palette. The iframe keeps playback on YouTube and the top page
    // stays ours, so those links can be refused.
    std::string idNarrow;
    idNarrow.reserve (videoId.size ());
    for (wchar_t c : videoId)
        idNarrow.push_back ((char) c);
    const std::string html =
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"referrer\" content=\"strict-origin-when-cross-origin\">"
        "<style>html,body{margin:0;height:100%;background:#000}"
        "iframe{border:0;width:100%;height:100%}</style></head><body>"
        "<iframe src=\"https://www.youtube-nocookie.com/embed/" +
        idNarrow +
        "?autoplay=1&rel=0&modestbranding=1&playsinline=1\" "
        "referrerpolicy=\"strict-origin-when-cross-origin\" "
        "allow=\"autoplay; encrypted-media; picture-in-picture; fullscreen\" "
        "allowfullscreen></iframe></body></html>";
    std::ofstream out (path.c_str (), std::ios::binary | std::ios::trunc);
    if (!out)
        return false;
    out << html;
    return out.good ();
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

GSErrCode GHYouTubeDialog::PaletteControlCallBack (Int32 referenceID, API_PaletteMessageID messageID, GS::IntPtr param)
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

    // Related videos stay inside the embed. A link that would replace the
    // whole palette (a YouTube app, an account page, some other site) is
    // refused. A normal watch link is turned back into the player.
    browser.onUrlWillChange += [this] (const DG::BrowserBase&, const DG::BrowserURLChangeArg& arg) -> bool
    {
        const std::wstring url = GS::ToWString (arg.newURL);
        if (IsPlayerPage (url) || IsEmbedUrl (url))
            return true;
        std::wstring id;
        if (ExtractVideoId (url, id))
            ShowVideo (id);
        return false;
    };
    browser.onUrlChanged += [this] (const DG::BrowserBase&, const DG::BrowserURLChangeArg& arg)
    {
        if (restoring)
            return;
        const std::wstring url = GS::ToWString (arg.newURL);
        if (IsPlayerPage (url))
            return;
        std::wstring id;
        if (IsEmbedUrl (url) && ExtractVideoId (url, id)) {
            currentVideoId = id;
            WriteSavedId (id);
            SetServedId (id);
            return;
        }
        // Same video already on screen would otherwise be ignored, which is
        // how a stray website stayed put. Drop the "already showing" flag so
        // the player is loaded again.
        playerShowing = false;
        if (ExtractVideoId (url, id))
            ShowVideo (id);
        else
            ShowVideo (currentVideoId.empty () ? std::wstring (kStarterId) : currentVideoId);
    };

    LoadCurrentVideo ();
}

GHYouTubeDialog::~GHYouTubeDialog ()
{
    EndEventProcessing ();
}

// --- Show / hide ---------------------------------------------------------------

void GHYouTubeDialog::ShowPalette ()
{
    Show ();
}

void GHYouTubeDialog::HidePalette ()
{
    Hide ();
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
    SetServedId (videoId);
    std::wstring page;
    const int port = EnsurePlayerServer ();
    if (port != 0) {
        page = L"http://127.0.0.1:" + std::to_wstring (port) + L"/player.html?v=" + videoId;
    } else {
        if (!WritePlayerHtml (videoId))
            return;
        page = FileUrl (PlayerHtmlPath ());
    }
    restoring = true;
    browser.LoadURL (GS::UniString (page.c_str ()));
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
    // Closing hides the palette; the instance survives and can be re-shown
    // from the Options menu or the palette bar.
    Hide ();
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
