#include "GHYouTubeDialog.hpp"

#include "DGModule.hpp"
#include "DG.h"
#include "ResourceIds.hpp"

#include "UniStringWStringConversion.hpp"

#include <windows.h>
#include <fstream>
#include <string>

static const GS::Guid gGHYouTubePaletteGuid ("9A4C2E7B-5D1F-4B6A-8E3C-2F7D9A0B4C5E");

// First launch has no saved video, so the player opens on YouTube's first
// ever video (19 s, always embeddable) - from there the embed player's own
// related-videos panel takes over, and every navigation after that is
// remembered and resumed automatically.
static const wchar_t* kStarterUrl = L"https://www.youtube.com/embed/jNQXAC9IVRw";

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

    // The embed player navigates its own URL bar internally (related videos,
    // next video, ...). Follow those changes and persist them, so the same
    // video is still here when ArchiCAD restarts.
    browser.onUrlChanged += [] (const DG::BrowserBase&, const DG::BrowserURLChangeArg& arg)
    {
        WriteSavedUrl (arg.newURL);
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

void GHYouTubeDialog::LoadCurrentVideo ()
{
    GS::UniString url = ReadSavedUrl ();
    if (url.IsEmpty ())
        url = kStarterUrl;

    // Resume with playback already going.
    std::wstring w = GS::ToWString (url);
    if (w.find (L"autoplay=") == std::wstring::npos) {
        w += (w.find (L'?') == std::wstring::npos ? L"?autoplay=1" : L"&autoplay=1");
        url = GS::UniString (w.c_str ());
    }

    browser.LoadURL (url);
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
